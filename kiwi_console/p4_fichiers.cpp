// =====================================================================
// p4_fichiers.cpp - see p4_fichiers.h
// API (port 8080):
//   GET  /fichiers                     explorer page
//   GET  /api/sd/liste?d=/folder       content of a folder (folders first)
//   GET  /api/sd/fichier?p=/x[&dl=1]   reading / download of a file
//   POST /api/sd/envoi?d=/folder       upload of files (multipart)
//   POST /api/sd/op  op=...            mkdir, rename, copy, move, delete (to the trash),
//                                      restore, empty (trash), destroy (in the trash only)
//   GET  /api/sd/corbeille             content of the trash with the original location
// Safety: absolute paths only, never "..", the root and /Corbeille cannot be deleted.
// Memory: buffers in PSRAM; big transfers refused if the internal DMA reserve is low (thresholds unchanged).
// =====================================================================
#include <Arduino.h>
#include <SD_MMC.h>
#include <WebServer.h>
#include "p4_fichiers.h"
#include "trad.h"
#include "p4_carte.h"
#include "plateforme.h"
#include "esp_heap_caps.h"
#include "p4_fichiers_page.h"

namespace fx {

static const char *CORB = "/Corbeille";
static const char *INDEX = "/Corbeille/.index.txt";
static WebServer *s_g = nullptr;
static File s_envoi;
static bool s_envoi_ok = false;
static String s_envoi_err;

static bool memoire_ok() { return heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL) >= p4::DMA_LIBRE_MIN + 8192; }
static void cors(WebServer &w) { w.sendHeader("Access-Control-Allow-Origin", "*"); w.sendHeader("Cache-Control", "no-store"); }
static void repondre(WebServer &w, int code, const String &t) { cors(w); w.send(code, "text/plain; charset=utf-8", t); }

static bool chemin_ok(const String &p)
{
    if (p.length() < 1 || p.length() > 200 || p[0] != '/') return false;
    if (p.indexOf("..") >= 0 || p.indexOf("//") >= 0 || p.indexOf('\\') >= 0) return false;
    for (size_t i = 0; i < p.length(); i++) { char c = p[i]; if ((uint8_t)c < 32 || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return false; }
    return true;
}
static bool nom_ok(const String &n)
{
    if (n.length() < 1 || n.length() > 100 || n == "." || n == "..") return false;
    return chemin_ok("/" + n) && n.indexOf('/') < 0;
}
static String base(const String &p) { int i = p.lastIndexOf('/'); return i >= 0 ? p.substring(i + 1) : p; }
static String parent(const String &p) { int i = p.lastIndexOf('/'); return i > 0 ? p.substring(0, i) : String("/"); }
static String joindre(const String &d, const String &n) { return d == "/" ? "/" + n : d + "/" + n; }
static bool protege(const String &p) { return p == "/" || p == CORB || p == INDEX; }
static bool est_dossier(const String &p) { File f = SD_MMC.open(p); bool d = f && f.isDirectory(); if (f) f.close(); return d; }

static void js(String &o, const String &s)
{
    o += '"';
    for (size_t i = 0; i < s.length(); i++) {
        char c = s[i];
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if ((uint8_t)c < 32) o += ' ';
        else o += c;
    }
    o += '"';
}

// a free name in the folder: "name", "name (2)", "name (3)"...
static String nom_libre(const String &d, const String &n)
{
    String p = joindre(d, n);
    if (!SD_MMC.exists(p)) return p;
    int pt = n.lastIndexOf('.');
    String a = pt > 0 ? n.substring(0, pt) : n, e = pt > 0 ? n.substring(pt) : String("");
    for (int k = 2; k < 100; k++) { p = joindre(d, a + " (" + String(k) + ")" + e); if (!SD_MMC.exists(p)) return p; }
    return "";
}

// ------------------------------------------------------------------ recursive copy / deletion
static uint8_t *s_tampon = nullptr;
static const size_t TAMPON = 16384;
static bool copier_fichier(const String &a, const String &b)
{
    if (!s_tampon) s_tampon = (uint8_t *)heap_caps_malloc(TAMPON, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_tampon) return false;
    File fa = SD_MMC.open(a, FILE_READ);
    if (!fa) return false;
    File fb = SD_MMC.open(b, FILE_WRITE);
    if (!fb) { fa.close(); return false; }
    bool ok = true;
    for (;;) {
        size_t n = fa.read(s_tampon, TAMPON);
        if (n == 0) break;
        if (fb.write(s_tampon, n) != n) { ok = false; break; }
        vTaskDelay(1);                                  // lets the other tasks of the core breathe
    }
    fa.close();
    fb.close();
    if (!ok) SD_MMC.remove(b);
    return ok;
}
static bool copier(const String &a, const String &b, int prof = 0)
{
    if (prof > 8) return false;
    if (!est_dossier(a)) return copier_fichier(a, b);
    if (!SD_MMC.mkdir(b)) return false;
    File d = SD_MMC.open(a);
    if (!d) return false;
    bool ok = true;
    for (File f = d.openNextFile(); f && ok; f = d.openNextFile()) {
        String n = base(String(f.path()));
        f.close();
        ok = copier(joindre(a, n), joindre(b, n), prof + 1);
    }
    d.close();
    return ok;
}
static bool effacer(const String &p, int prof = 0)
{
    if (prof > 8 || protege(p)) return false;
    if (!est_dossier(p)) return SD_MMC.remove(p);
    File d = SD_MMC.open(p);
    if (!d) return false;
    // the names first (nothing is deleted during the walk)
    String noms[32];
    bool ok = true;
    for (;;) {
        int k = 0;
        d.rewindDirectory();
        for (File f = d.openNextFile(); f && k < 32; f = d.openNextFile()) { noms[k++] = base(String(f.path())); f.close(); }
        if (!k) break;
        for (int i = 0; i < k && ok; i++) ok = effacer(joindre(p, noms[i]), prof + 1);
        if (!ok) break;
    }
    d.close();
    return ok && SD_MMC.rmdir(p);
}

// ------------------------------------------------------------------ trash
static bool corbeille_prete() { return SD_MMC.exists(CORB) || SD_MMC.mkdir(CORB); }
static String vers_corbeille(const String &p)
{
    if (!corbeille_prete()) return "";
    char id[24];
    snprintf(id, sizeof id, "T%08lX", (unsigned long)(millis() ^ (esp_random() & 0xFFFF0000u)));
    String dst = joindre(CORB, String(id) + "_" + base(p));
    if (!SD_MMC.rename(p, dst)) return "";
    File ix = SD_MMC.open(INDEX, FILE_APPEND);
    if (ix) { ix.print(base(dst)); ix.print('\t'); ix.print(p); ix.print('\n'); ix.close(); }
    return base(dst);
}
// original location of an item of the trash (empty: unknown); removes the line if retirer
static String origine(const String &id, bool retirer)
{
    File ix = SD_MMC.open(INDEX, FILE_READ);
    if (!ix) return "";
    String reste, trouve;
    while (ix.available()) {
        String l = ix.readStringUntil('\n');
        int t = l.indexOf('\t');
        if (t < 0) continue;
        if (l.substring(0, t) == id && !trouve.length()) { trouve = l.substring(t + 1); continue; }
        if (SD_MMC.exists(joindre(CORB, l.substring(0, t)))) { reste += l; reste += '\n'; }
    }
    ix.close();
    if (retirer) { File o = SD_MMC.open(INDEX, FILE_WRITE); if (o) { o.print(reste); o.close(); } }
    return trouve;
}

// ------------------------------------------------------------------ requests
static void api_liste(WebServer &w)
{
    if (!plat_sd()) { repondre(w, 503, "Pas de carte SD"); return; }
    String d = w.hasArg("d") ? w.arg("d") : String("/");
    if (!chemin_ok(d)) { repondre(w, 400, "Chemin invalide"); return; }
    File dir = SD_MMC.open(d);
    if (!dir || !dir.isDirectory()) { repondre(w, 404, "Dossier introuvable"); return; }
    String o;
    o.reserve(4096);
    o = "{\"d\":";
    js(o, d);
    o += ",\"libre\":";
    js(o, String(plat_sd_etat()));
    o += ",\"e\":[";
    int n = 0;
    for (File f = dir.openNextFile(); f && n < 600; f = dir.openNextFile()) {
        String nm = base(String(f.path()));
        if (nm.length() && nm[0] == '.') { f.close(); continue; }   // hidden files (trash index)
        if (n++) o += ',';
        o += "{\"n\":";
        js(o, nm);
        o += ",\"t\":" + String(f.isDirectory() ? 1 : 0) + ",\"s\":" + String((unsigned long)f.size()) + ",\"m\":" + String((unsigned long)f.getLastWrite()) + "}";
        f.close();
    }
    dir.close();
    o += "]}";
    cors(w);
    w.send(200, "application/json", o);
}

static const char *type_mime(const String &p)
{
    String e = p;
    e.toLowerCase();
    if (e.endsWith(".jpg") || e.endsWith(".jpeg")) return "image/jpeg";
    if (e.endsWith(".png")) return "image/png";
    if (e.endsWith(".bmp")) return "image/bmp";
    if (e.endsWith(".wav")) return "audio/wav";
    if (e.endsWith(".mp3")) return "audio/mpeg";
    if (e.endsWith(".txt") || e.endsWith(".log") || e.endsWith(".csv")) return "text/plain; charset=utf-8";
    if (e.endsWith(".json")) return "application/json";
    if (e.endsWith(".htm") || e.endsWith(".html")) return "text/plain; charset=utf-8";   // never executed in the page
    return "application/octet-stream";
}

static void api_fichier(WebServer &w)
{
    if (!plat_sd()) { repondre(w, 503, "Pas de carte SD"); return; }
    String p = w.arg("p");
    if (!chemin_ok(p) || est_dossier(p)) { repondre(w, 400, "Chemin invalide"); return; }
    if (!memoire_ok()) { repondre(w, 503, "Mémoire DMA basse : réessaie dans un instant"); return; }
    File f = SD_MMC.open(p, FILE_READ);
    if (!f) { repondre(w, 404, "Introuvable"); return; }
    cors(w);
    if (w.hasArg("dl")) w.sendHeader("Content-Disposition", "attachment; filename=\"" + base(p) + "\"");
    w.streamFile(f, type_mime(p));
    f.close();
}

static void envoi_fin(WebServer &w)
{
    if (s_envoi_ok) repondre(w, 200, "ok");
    else repondre(w, 500, s_envoi_err.length() ? s_envoi_err : String("Envoi refusé"));
}
static void envoi_morceau(WebServer &w)
{
    HTTPUpload &u = w.upload();
    if (u.status == UPLOAD_FILE_START) {
        s_envoi_ok = false;
        s_envoi_err = "";
        String d = w.hasArg("d") ? w.arg("d") : String("/");
        String n = base(u.filename);
        if (!plat_sd()) { s_envoi_err = "Pas de carte SD"; return; }
        if (!memoire_ok()) { s_envoi_err = "Mémoire DMA basse : réessaie dans un instant"; return; }
        if (!chemin_ok(d) || !nom_ok(n) || !est_dossier(d) || d.startsWith(CORB)) { s_envoi_err = "Nom ou dossier invalide"; return; }
        String p = nom_libre(d, n);
        if (!p.length()) { s_envoi_err = "Nom déjà pris"; return; }
        s_envoi = SD_MMC.open(p, FILE_WRITE);
        if (!s_envoi) { s_envoi_err = "Écriture impossible"; return; }
        s_envoi_ok = true;
    } else if (u.status == UPLOAD_FILE_WRITE) {
        if (s_envoi_ok && s_envoi.write(u.buf, u.currentSize) != u.currentSize) { s_envoi_ok = false; s_envoi_err = "Carte pleine ?"; }
    } else if (u.status == UPLOAD_FILE_END || u.status == UPLOAD_FILE_ABORTED) {
        if (s_envoi) s_envoi.close();
        if (u.status == UPLOAD_FILE_ABORTED) { s_envoi_ok = false; s_envoi_err = "Envoi interrompu"; }
    }
}

static void api_op(WebServer &w)
{
    if (!plat_sd()) { repondre(w, 503, "Pas de carte SD"); return; }
    String op = w.arg("op"), a = w.arg("a"), b = w.arg("b");
    if (op == "mkdir") {
        if (!chemin_ok(a) || !nom_ok(b) || a.startsWith(CORB)) { repondre(w, 400, "Nom invalide"); return; }
        String p = nom_libre(a, b);
        if (!p.length() || !SD_MMC.mkdir(p)) { repondre(w, 500, "Création impossible"); return; }
        repondre(w, 200, p);
        return;
    }
    if (op == "vider") {                               // empty the trash (the page asks for confirmation)
        if (w.arg("confirme") != "1") { repondre(w, 400, "Confirmation manquante"); return; }
        File d = SD_MMC.open(CORB);
        bool ok = true;
        if (d) {
            String noms[32];
            for (;;) {
                int k = 0;
                d.rewindDirectory();
                for (File f = d.openNextFile(); f && k < 32; f = d.openNextFile()) {
                    String n = base(String(f.path()));
                    f.close();
                    if (n != ".index.txt") noms[k++] = n;
                }
                if (!k) break;
                for (int i = 0; i < k && ok; i++) ok = effacer(joindre(CORB, noms[i]));
                if (!ok) break;
            }
            d.close();
        }
        SD_MMC.remove(INDEX);
        repondre(w, ok ? 200 : 500, ok ? "ok" : "Suppression incomplète");
        return;
    }
    if (!chemin_ok(a) || protege(a) || !SD_MMC.exists(a)) { repondre(w, 400, "Élément invalide"); return; }
    if (op == "renommer") {
        if (!nom_ok(b)) { repondre(w, 400, "Nom invalide"); return; }
        String p = joindre(parent(a), b);
        if (SD_MMC.exists(p)) { repondre(w, 409, "Ce nom existe déjà"); return; }
        if (!SD_MMC.rename(a, p)) { repondre(w, 500, "Renommage impossible"); return; }
        repondre(w, 200, p);
        return;
    }
    if (op == "copier" || op == "deplacer") {
        if (!chemin_ok(b) || !est_dossier(b) || b.startsWith(CORB)) { repondre(w, 400, "Destination invalide"); return; }
        if (b == a || b.startsWith(a + "/")) { repondre(w, 400, "Un dossier ne peut pas aller dans lui-même"); return; }
        if (!memoire_ok()) { repondre(w, 503, "Mémoire DMA basse : réessaie dans un instant"); return; }
        String p = nom_libre(b, base(a));
        if (!p.length()) { repondre(w, 409, "Nom déjà pris"); return; }
        bool ok = op == "copier" ? copier(a, p) : SD_MMC.rename(a, p);
        if (!ok && op == "copier" && SD_MMC.exists(p)) effacer(p);
        repondre(w, ok ? 200 : 500, ok ? p : String("Opération impossible (carte pleine ?)"));
        return;
    }
    if (op == "supprimer") {                           // to the trash: always restorable
        if (a.startsWith(String(CORB) + "/")) { repondre(w, 400, "Déjà dans la corbeille"); return; }
        String id = vers_corbeille(a);
        repondre(w, id.length() ? 200 : 500, id.length() ? id : String("Déplacement vers la corbeille impossible"));
        return;
    }
    if (op == "restaurer" || op == "detruire") {       // a = /Corbeille/<id>
        if (!a.startsWith(String(CORB) + "/")) { repondre(w, 400, "Pas dans la corbeille"); return; }
        String id = base(a);
        if (op == "detruire") {
            if (w.arg("confirme") != "1") { repondre(w, 400, "Confirmation manquante"); return; }
            bool ok = effacer(a);
            origine(id, true);
            repondre(w, ok ? 200 : 500, ok ? "ok" : "Suppression impossible");
            return;
        }
        String o = origine(id, false);
        if (!o.length()) o = joindre("/", id.length() > 10 ? id.substring(10) : id);
        String d = parent(o);
        if (!SD_MMC.exists(d)) d = "/";
        String p = nom_libre(d, base(o));
        if (!p.length() || !SD_MMC.rename(a, p)) { repondre(w, 500, "Restauration impossible"); return; }
        origine(id, true);
        repondre(w, 200, p);
        return;
    }
    repondre(w, 400, "Opération inconnue");
}

static void api_corbeille(WebServer &w)
{
    if (!plat_sd()) { repondre(w, 503, "Pas de carte SD"); return; }
    String o = "{\"e\":[";
    File d = SD_MMC.open(CORB);
    int n = 0;
    if (d && d.isDirectory())
        for (File f = d.openNextFile(); f && n < 400; f = d.openNextFile()) {
            String id = base(String(f.path()));
            bool dir = f.isDirectory();
            unsigned long s = (unsigned long)f.size(), m = (unsigned long)f.getLastWrite();
            f.close();
            if (id.length() && id[0] == '.') continue;
            if (n++) o += ',';
            o += "{\"id\":";
            js(o, id);
            o += ",\"o\":";
            js(o, origine(id, false));
            o += ",\"t\":" + String(dir ? 1 : 0) + ",\"s\":" + String(s) + ",\"m\":" + String(m) + "}";
        }
    if (d) d.close();
    o += "]}";
    cors(w);
    w.send(200, "application/json", o);
}

void routes(WebServer &g)
{
    s_g = &g;
    WebServer *p = &g;
    g.on("/fichiers", HTTP_GET, [p] { p->sendHeader("Cache-Control", "no-store"); p->send_P(200, "text/html; charset=utf-8", PAGE_FICHIERS); });
    g.on("/api/sd/liste", HTTP_GET, [p] { api_liste(*p); });
    g.on("/api/sd/fichier", HTTP_GET, [p] { api_fichier(*p); });
    g.on("/api/sd/op", HTTP_POST, [p] { api_op(*p); });
    g.on("/api/sd/corbeille", HTTP_GET, [p] { api_corbeille(*p); });
    g.on("/api/sd/envoi", HTTP_POST, [p] { envoi_fin(*p); }, [p] { envoi_morceau(*p); });
}

void renvoi(WebServer &w)
{
    WebServer *p = &w;
    w.on("/fichiers", HTTP_GET, [p] {
        String u = "http://" + p->client().localIP().toString() + ":8080/fichiers";
        u += "?l=";
        u += p->hasArg("l") ? (p->arg("l") == "en" ? "en" : "fr") : (tr::en() ? "en" : "fr");   // board language by default
        p->sendHeader("Location", u);
        p->send(302, "text/plain", "");
    });
}

}  // namespace fx
