// json.h — küçük JSON ayrıştırıcı (yalnızca okuma). Tek dosya, statik fonksiyonlar.
//   JVal *v = json_parse(text);  jget(v, "a"), jidx(arr, 0), jstr(x), jnum(x);  json_free(v);
#ifndef JSON_H
#define JSON_H
#include <stdlib.h>
#include <string.h>

typedef enum { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ } JType;
typedef struct JVal { JType t; double n; char *s, *key; struct JVal *child, *next; } JVal;

typedef struct { const char *p; int depth; } JP_;

static void json_free(JVal *v) {
    while (v) { JVal *n = v->next; json_free(v->child); free(v->s); free(v->key); free(v); v = n; }
}
static JVal *jnew_(JType t) { JVal *v = calloc(1, sizeof *v); v->t = t; return v; }
static void jws_(JP_ *j) { while (*j->p == ' ' || *j->p == '\n' || *j->p == '\r' || *j->p == '\t') j->p++; }
static int jhex_(const char *p, unsigned *out) {
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i]; v <<= 4;
        if (c >= '0' && c <= '9') v |= c - '0';
        else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
        else return 0;
    }
    *out = v; return 1;
}
static char *jstring_(JP_ *j) {          // j->p '"' üzerinde
    size_t cap = 32, n = 0; char *o = malloc(cap);
    j->p++;
    while (*j->p && *j->p != '"') {
        if (n + 5 > cap) { cap *= 2; o = realloc(o, cap); }
        unsigned c = (unsigned char)*j->p++;
        if (c == '\\') {
            char e = *j->p;
            if (!e) break;
            j->p++;
            if (e == 'u') {
                unsigned cp;
                if (!jhex_(j->p, &cp)) continue;
                j->p += 4;
                if (cp >= 0xD800 && cp < 0xDC00 && j->p[0] == '\\' && j->p[1] == 'u') {
                    unsigned lo;
                    if (jhex_(j->p + 2, &lo) && lo >= 0xDC00 && lo < 0xE000) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); j->p += 6; }
                }
                if (cp < 0x80) o[n++] = (char)cp;
                else if (cp < 0x800) { o[n++] = (char)(0xC0 | cp >> 6); o[n++] = (char)(0x80 | (cp & 63)); }
                else if (cp < 0x10000) { o[n++] = (char)(0xE0 | cp >> 12); o[n++] = (char)(0x80 | ((cp >> 6) & 63)); o[n++] = (char)(0x80 | (cp & 63)); }
                else { o[n++] = (char)(0xF0 | cp >> 18); o[n++] = (char)(0x80 | ((cp >> 12) & 63)); o[n++] = (char)(0x80 | ((cp >> 6) & 63)); o[n++] = (char)(0x80 | (cp & 63)); }
                continue;
            }
            c = e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e == 'b' ? '\b' : e == 'f' ? '\f' : (unsigned char)e;
        }
        o[n++] = (char)c;
    }
    if (*j->p == '"') j->p++;
    o[n] = 0;
    return o;
}
static JVal *jvalue_(JP_ *j) {
    jws_(j);
    if (++j->depth > 64) return NULL;
    JVal *v = NULL;
    char c = *j->p;
    if (c == '{' || c == '[') {
        int obj = c == '{';
        v = jnew_(obj ? J_OBJ : J_ARR); j->p++;
        JVal **tail = &v->child;
        jws_(j);
        if (*j->p == (obj ? '}' : ']')) { j->p++; goto ok; }
        for (;;) {
            char *k = NULL;
            jws_(j);
            if (obj) {
                if (*j->p != '"') goto fail;
                k = jstring_(j); jws_(j);
                if (*j->p != ':') { free(k); goto fail; }
                j->p++;
            }
            JVal *m = jvalue_(j);
            if (!m) { free(k); goto fail; }
            m->key = k; *tail = m; tail = &m->next;
            jws_(j);
            if (*j->p == ',') { j->p++; continue; }
            if (*j->p == (obj ? '}' : ']')) { j->p++; break; }
            goto fail;
        }
    } else if (c == '"') { v = jnew_(J_STR); v->s = jstring_(j); }
    else if (!strncmp(j->p, "true", 4))  { v = jnew_(J_BOOL); v->n = 1; j->p += 4; }
    else if (!strncmp(j->p, "false", 5)) { v = jnew_(J_BOOL); j->p += 5; }
    else if (!strncmp(j->p, "null", 4))  { v = jnew_(J_NULL); j->p += 4; }
    else if (c == '-' || (c >= '0' && c <= '9')) { char *e; v = jnew_(J_NUM); v->n = strtod(j->p, &e); j->p = e; }
    else return NULL;
ok:
    j->depth--;
    return v;
fail:
    json_free(v);
    return NULL;
}
static JVal *json_parse(const char *text) { if (!text) return NULL; JP_ j = { text, 0 }; return jvalue_(&j); }

static JVal *jget(JVal *o, const char *k) {
    if (!o || o->t != J_OBJ) return NULL;
    for (JVal *c = o->child; c; c = c->next) if (c->key && !strcmp(c->key, k)) return c;
    return NULL;
}
static JVal *jidx(JVal *a, int i) {
    if (!a || (a->t != J_ARR && a->t != J_OBJ)) return NULL;
    for (JVal *c = a->child; c; c = c->next) if (i-- == 0) return c;
    return NULL;
}
static int jlen(JVal *a) { int n = 0; if (a) for (JVal *c = a->child; c; c = c->next) n++; return n; }
static const char *jstr(JVal *v) { return v && v->t == J_STR ? v->s : ""; }
static double jnum(JVal *v) { return v && (v->t == J_NUM || v->t == J_BOOL) ? v->n : 0; }

#endif
