/*
 * Bateria - Caja de ritmos con interfaz GTK3.
 *
 * 16 pads, sonidos de batería sintetizados y teclas totalmente configurables.
 * La configuración se guarda en ~/.config/bateria/bateria.conf
 *
 * Compilar:  make
 * Ejecutar:  ./bateria
 */

#include <gtk/gtk.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_mixer.h>

#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NUM_PADS        16
#define SAMPLE_RATE     44100
#define DEFAULT_VOLUME  80

typedef enum {
    SND_KICK,
    SND_KICK808,
    SND_SNARE,
    SND_HAT,
    SND_OPENHAT,
    SND_TOM1,
    SND_TOM2,
    SND_TOM3,
    SND_CRASH,
    SND_RIDE,
    SND_CLAP,
    SND_COWBELL,
    SND_RIM,
    SND_SHAKER,
    SND_CONGA,
    SND_TIMBAL
} SoundId;

typedef struct {
    const char *id;
    const char *title;
    const char *default_key;
    SoundId sound;
    int group;
} PadDef;

static const PadDef pad_defs[NUM_PADS] = {
    { "pad0",  "Bombo",          "space", SND_KICK,    0 },
    { "pad1",  "Caja",           "a",     SND_SNARE,   0 },
    { "pad2",  "Hi-hat",         "s",     SND_HAT,     1 },
    { "pad3",  "Hi-hat abierto", "d",     SND_OPENHAT, 1 },
    { "pad4",  "Tom 1",          "f",     SND_TOM1,    2 },
    { "pad5",  "Tom 2",          "g",     SND_TOM2,    2 },
    { "pad6",  "Tom 3",          "h",     SND_TOM3,    2 },
    { "pad7",  "Crash",          "j",     SND_CRASH,   3 },
    { "pad8",  "Ride",           "k",     SND_RIDE,    3 },
    { "pad9",  "Palmas",         "l",     SND_CLAP,    0 },
    { "pad10", "Cencerro",       "z",     SND_COWBELL, 2 },
    { "pad11", "Aro",            "x",     SND_RIM,     0 },
    { "pad12", "Shaker",         "c",     SND_SHAKER,  1 },
    { "pad13", "Conga",          "v",     SND_CONGA,   2 },
    { "pad14", "Timbal",         "b",     SND_TIMBAL,  2 },
    { "pad15", "Bombo 808",      "n",     SND_KICK808, 0 }
};

typedef struct {
    guint keyval;
    GtkWidget *button;
    GtkWidget *name_label;
    GtkWidget *key_label;
    Mix_Chunk *chunk;
    guint flash_source;
} Pad;

typedef struct {
    GtkWidget *window;
    GtkWidget *status;
    GtkWidget *hint;
    GtkWidget *config_toggle;
    GtkWidget *reset_button;
    GtkWidget *volume_scale;
    GtkWidget *capture_warning;

    int volume;
    gboolean config_mode;
    gboolean audio_ready;
    gboolean sdl_initialized;
    gboolean mix_opened;

    Pad pads[NUM_PADS];
    GHashTable *pressed;
    char *config_path;
} App;

static App app;
static gint capture_pad = -1;
static GtkWidget *capture_dialog = NULL;

/* ------------------------------------------------------------------ */
/* Teclas                                                             */
/* ------------------------------------------------------------------ */

static gboolean is_modifier_key(guint kv)
{
    switch (kv) {
    case GDK_KEY_Shift_L:
    case GDK_KEY_Shift_R:
    case GDK_KEY_Control_L:
    case GDK_KEY_Control_R:
    case GDK_KEY_Alt_L:
    case GDK_KEY_Alt_R:
    case GDK_KEY_Meta_L:
    case GDK_KEY_Meta_R:
    case GDK_KEY_Super_L:
    case GDK_KEY_Super_R:
    case GDK_KEY_Hyper_L:
    case GDK_KEY_Hyper_R:
    case GDK_KEY_Caps_Lock:
    case GDK_KEY_Shift_Lock:
    case GDK_KEY_Num_Lock:
    case GDK_KEY_ISO_Level3_Shift:
    case GDK_KEY_ISO_Level5_Shift:
    case GDK_KEY_Mode_switch:
        return TRUE;
    default:
        return FALSE;
    }
}

static guint normalize_key(guint kv)
{
    if (kv == 0 || kv == GDK_KEY_VoidSymbol)
        return 0;
    return gdk_keyval_to_lower(kv);
}

static char *key_to_string(guint kv)
{
    const char *name;

    if (kv == 0)
        return g_strdup("");

    name = gdk_keyval_name(kv);
    if (name != NULL)
        return g_strdup(name);

    return g_strdup_printf("0x%x", kv);
}

static guint key_from_string(const char *s)
{
    guint kv;

    if (s == NULL || *s == '\0')
        return 0;

    if (g_str_has_prefix(s, "0x"))
        kv = (guint)g_ascii_strtoull(s + 2, NULL, 16);
    else
        kv = gdk_keyval_from_name(s);

    return normalize_key(kv);
}

static char *key_display_name(guint kv)
{
    static const struct {
        guint kv;
        const char *text;
    } special[] = {
        { GDK_KEY_space,      "ESPACIO"   },
        { GDK_KEY_Return,     "INTRO"     },
        { GDK_KEY_KP_Enter,   "INTRO"     },
        { GDK_KEY_Tab,        "TAB"       },
        { GDK_KEY_BackSpace,  "RETROCESO" },
        { GDK_KEY_Escape,     "ESC"       },
        { GDK_KEY_Delete,     "SUPR"      },
        { GDK_KEY_Insert,     "INSERT"    },
        { GDK_KEY_Home,       "INICIO"    },
        { GDK_KEY_End,        "FIN"       },
        { GDK_KEY_Page_Up,    "RE PÁG"    },
        { GDK_KEY_Page_Down,  "AV PÁG"    },
        { GDK_KEY_Up,         "ARRIBA"    },
        { GDK_KEY_Down,       "ABAJO"     },
        { GDK_KEY_Left,       "IZQUIERDA" },
        { GDK_KEY_Right,      "DERECHA"   },
        { GDK_KEY_Menu,       "MENÚ"      },
        { GDK_KEY_Print,      "IMPR PANT" },
        { GDK_KEY_Caps_Lock,  "BLOQ MAY"  },
    };

    if (kv == 0)
        return g_strdup("—");

    for (guint i = 0; i < G_N_ELEMENTS(special); i++) {
        if (special[i].kv == kv)
            return g_strdup(special[i].text);
    }

    gunichar uc = gdk_keyval_to_unicode(kv);
    if (uc != 0 && g_unichar_isprint(uc)) {
        gunichar up = g_unichar_toupper(uc);
        char *out = g_ucs4_to_utf8(&up, 1, NULL, NULL, NULL);
        if (out != NULL)
            return out;
    }

    const char *name = gdk_keyval_name(kv);
    if (name == NULL)
        return g_strdup("?");

    char *out = g_strdup(name);
    for (char *p = out; *p != '\0'; p++) {
        if (*p == '_')
            *p = ' ';
    }
    char *upper = g_utf8_strup(out, -1);
    g_free(out);
    return upper;
}

/* ------------------------------------------------------------------ */
/* Configuración                                                      */
/* ------------------------------------------------------------------ */

static void config_init(void)
{
    char *dir = g_build_filename(g_get_user_config_dir(), "bateria", NULL);
    g_mkdir_with_parents(dir, 0700);
    app.config_path = g_build_filename(dir, "bateria.conf", NULL);
    g_free(dir);
}

static void load_config(void)
{
    GKeyFile *kf;
    GError *error = NULL;
    int i;

    for (i = 0; i < NUM_PADS; i++)
        app.pads[i].keyval = key_from_string(pad_defs[i].default_key);

    app.volume = DEFAULT_VOLUME;

    kf = g_key_file_new();
    if (!g_key_file_load_from_file(kf, app.config_path, G_KEY_FILE_NONE, &error)) {
        g_clear_error(&error);
        g_key_file_free(kf);
        return;
    }

    for (i = 0; i < NUM_PADS; i++) {
        if (g_key_file_has_key(kf, "keys", pad_defs[i].id, NULL)) {
            char *s = g_key_file_get_string(kf, "keys", pad_defs[i].id, NULL);
            if (s != NULL) {
                app.pads[i].keyval = key_from_string(s);
                g_free(s);
            }
        }
    }

    if (g_key_file_has_key(kf, "general", "volume", NULL)) {
        int volume = g_key_file_get_integer(kf, "general", "volume", NULL);
        if (volume >= 0 && volume <= 100)
            app.volume = volume;
    }

    g_key_file_free(kf);
}

static void save_config(void)
{
    GKeyFile *kf;
    GError *error = NULL;
    int i;

    if (app.config_path == NULL)
        return;

    kf = g_key_file_new();
    g_key_file_set_integer(kf, "general", "volume", app.volume);

    for (i = 0; i < NUM_PADS; i++) {
        char *s = key_to_string(app.pads[i].keyval);
        g_key_file_set_string(kf, "keys", pad_defs[i].id, s);
        g_free(s);
    }

    if (!g_key_file_save_to_file(kf, app.config_path, &error)) {
        g_printerr("No se pudo guardar %s: %s\n",
                   app.config_path, error != NULL ? error->message : "error desconocido");
        g_clear_error(&error);
    }

    g_key_file_free(kf);
}

/* ------------------------------------------------------------------ */
/* Hoja de estilos                                                    */
/* ------------------------------------------------------------------ */

static const char *css_data =
    "window {"
    "  background-color: #14151b;"
    "  color: #eceef4;"
    "}"
    "headerbar {"
    "  background-image: linear-gradient(to bottom, #272a35, #1b1d25);"
    "  border-bottom: 1px solid #05060a;"
    "  box-shadow: inset 0 -1px 0 rgba(255,255,255,0.05), 0 2px 10px rgba(0,0,0,0.55);"
    "  min-height: 50px;"
    "}"
    "headerbar .title {"
    "  color: #ffffff;"
    "  font-weight: 700;"
    "  font-size: 18px;"
    "}"
    "headerbar .subtitle {"
    "  color: #8b91a5;"
    "  font-size: 11px;"
    "}"
    "headerbar button {"
    "  background-image: none;"
    "  background-color: rgba(255,255,255,0.06);"
    "  border: 1px solid rgba(255,255,255,0.10);"
    "  border-radius: 8px;"
    "  color: #d9dce6;"
    "  padding: 5px 12px;"
    "  box-shadow: none;"
    "  text-shadow: none;"
    "}"
    "headerbar button:hover {"
    "  background-color: rgba(255,255,255,0.13);"
    "}"
    "headerbar button:checked {"
    "  background-image: linear-gradient(to bottom, #ffad55, #f2760c);"
    "  color: #1b1206;"
    "  border-color: #ffc879;"
    "  font-weight: 700;"
    "}"
    "headerbar scale trough {"
    "  background-color: rgba(0,0,0,0.45);"
    "  border-radius: 6px;"
    "  min-height: 6px;"
    "}"
    "headerbar scale highlight {"
    "  background-image: linear-gradient(to right, #ff9f43, #ffd28a);"
    "  border-radius: 6px;"
    "}"
    "headerbar scale slider {"
    "  background-color: #ffe3b3;"
    "  border: 1px solid #a66a12;"
    "  box-shadow: 0 1px 3px rgba(0,0,0,0.6);"
    "  min-width: 14px;"
    "  min-height: 14px;"
    "}"
    ".pad-grid {"
    "  background-color: #14151b;"
    "}"
    "button.pad {"
    "  background-image: linear-gradient(to bottom, #343847, #22252f);"
    "  background-color: #2a2d38;"
    "  border: 1px solid #0c0d11;"
    "  border-top-width: 3px;"
    "  border-radius: 13px;"
    "  box-shadow: 0 3px 0 rgba(0,0,0,0.55), 0 8px 18px rgba(0,0,0,0.35), inset 0 1px 0 rgba(255,255,255,0.08);"
    "  padding: 8px;"
    "  color: #eef0f6;"
    "  text-shadow: 0 1px 2px rgba(0,0,0,0.6);"
    "  transition: 120ms ease-out;"
    "}"
    "button.pad:hover {"
    "  background-image: linear-gradient(to bottom, #414658, #2a2e3a);"
    "}"
    "button.pad.g0 { border-top-color: #ef5350; }"
    "button.pad.g1 { border-top-color: #ffb74d; }"
    "button.pad.g2 { border-top-color: #26c6da; }"
    "button.pad.g3 { border-top-color: #ab47bc; }"
    "button.pad.hit {"
    "  background-image: linear-gradient(to bottom, #ffcf80, #ff8c1a);"
    "  border-color: #ffe3b3;"
    "  box-shadow: 0 0 0 rgba(0,0,0,0), 0 0 26px rgba(255,150,40,0.75), inset 0 2px 8px rgba(120,60,0,0.45);"
    "  color: #201304;"
    "  text-shadow: none;"
    "}"
    "button.pad label.pad-name {"
    "  font-weight: 700;"
    "  font-size: 15px;"
    "  color: #f5f6fa;"
    "}"
    "button.pad.hit label.pad-name { color: #201304; }"
    "button.pad label.keycap {"
    "  font-family: \"DejaVu Sans Mono\", monospace;"
    "  font-size: 11px;"
    "  font-weight: 700;"
    "  color: #f0f2f8;"
    "  background-color: rgba(0,0,0,0.38);"
    "  border: 1px solid rgba(255,255,255,0.14);"
    "  border-radius: 6px;"
    "  padding: 2px 8px;"
    "}"
    "button.pad.hit label.keycap {"
    "  color: #201304;"
    "  background-color: rgba(255,255,255,0.55);"
    "  border-color: rgba(0,0,0,0.25);"
    "}"
    ".statusbar {"
    "  background-color: #101116;"
    "  border-top: 1px solid #05060a;"
    "  padding: 8px 16px;"
    "}"
    ".status {"
    "  color: #9aa0b3;"
    "  font-size: 12px;"
    "}"
    ".hint {"
    "  color: #626879;"
    "  font-size: 11px;"
    "}"
    ".capture-heading {"
    "  color: #9aa0b3;"
    "  font-size: 13px;"
    "}"
    ".capture-title {"
    "  color: #ffb347;"
    "  font-size: 24px;"
    "  font-weight: 700;"
    "}"
    ".capture-hint {"
    "  color: #757b8e;"
    "  font-size: 11px;"
    "}"
    ".capture-warning {"
    "  color: #ff8a80;"
    "  font-size: 12px;"
    "}";

/* ------------------------------------------------------------------ */
/* Audio: sonidos de batería sintetizados                             */
/* ------------------------------------------------------------------ */

#define TWO_PI (2.0 * M_PI)

static guint32 rng_state = 0x9e3779b9u;

static double frand(void)
{
    guint32 x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state = x;
    return (double)x / 2147483648.0 - 1.0;
}

static double softclip(double x)
{
    return tanh(x);
}

static double sound_duration(SoundId id)
{
    switch (id) {
    case SND_KICK:     return 0.45;
    case SND_KICK808:  return 1.10;
    case SND_SNARE:    return 0.35;
    case SND_HAT:      return 0.12;
    case SND_OPENHAT:  return 0.70;
    case SND_TOM1:
    case SND_TOM2:
    case SND_TOM3:     return 0.60;
    case SND_CRASH:    return 2.20;
    case SND_RIDE:     return 2.00;
    case SND_CLAP:     return 0.50;
    case SND_COWBELL:  return 0.40;
    case SND_RIM:      return 0.10;
    case SND_SHAKER:   return 0.16;
    case SND_CONGA:    return 0.45;
    case SND_TIMBAL:   return 0.35;
    }
    return 0.30;
}

static double sound_gain(SoundId id)
{
    switch (id) {
    case SND_KICK:     return 1.00;
    case SND_KICK808:  return 1.00;
    case SND_SNARE:    return 0.95;
    case SND_HAT:      return 0.52;
    case SND_OPENHAT:  return 0.52;
    case SND_TOM1:
    case SND_TOM2:
    case SND_TOM3:     return 0.88;
    case SND_CRASH:    return 0.62;
    case SND_RIDE:     return 0.55;
    case SND_CLAP:     return 0.85;
    case SND_COWBELL:  return 0.72;
    case SND_RIM:      return 0.80;
    case SND_SHAKER:   return 0.50;
    case SND_CONGA:    return 0.88;
    case SND_TIMBAL:   return 0.85;
    }
    return 0.80;
}

static void gen_hat(float *b, int n, double decay)
{
    double hp = 0.0, prev = 0.0, hp2 = 0.0, prev2 = 0.0;

    for (int i = 0; i < n; i++) {
        double t = (double)i / SAMPLE_RATE;
        double x = frand();
        hp = 0.75 * (hp + x - prev);
        prev = x;
        hp2 = 0.55 * (hp2 + hp - prev2);
        prev2 = hp;

        double metal = (sin(TWO_PI * 6300.0 * t) + sin(TWO_PI * 9800.0 * t)) * 0.05;
        double env = exp(-t * decay);
        b[i] = (float)softclip((hp2 * 1.8 + metal) * env);
    }
}

static void gen_tom(float *b, int n, double f0)
{
    double phase = 0.0;

    for (int i = 0; i < n; i++) {
        double t = (double)i / SAMPLE_RATE;
        double f = f0 * (0.72 + 0.28 * exp(-t * 16.0));
        phase += TWO_PI * f / SAMPLE_RATE;

        double body = sin(phase) * exp(-t * 8.5);
        double over = sin(phase * 2.0) * 0.20 * exp(-t * 13.0);
        double click = (t < 0.004) ? frand() * exp(-t * 300.0) * 0.40 : 0.0;
        b[i] = (float)softclip(1.5 * body + over + click);
    }
}

static void gen_sound(SoundId id, float *b, int n)
{
    double t;

    switch (id) {
    case SND_KICK: {
        double phase = 0.0;
        for (int i = 0; i < n; i++) {
            t = (double)i / SAMPLE_RATE;
            double f = 48.0 + 125.0 * exp(-t * 32.0);
            phase += TWO_PI * f / SAMPLE_RATE;
            double body = sin(phase) * exp(-t * 7.5);
            double click = (t < 0.006) ? frand() * exp(-t * 450.0) * 0.9 : 0.0;
            b[i] = (float)softclip(1.8 * body + click);
        }
        break;
    }
    case SND_KICK808: {
        double phase = 0.0;
        for (int i = 0; i < n; i++) {
            t = (double)i / SAMPLE_RATE;
            double f = 36.0 + 100.0 * exp(-t * 18.0);
            phase += TWO_PI * f / SAMPLE_RATE;
            double body = sin(phase) * exp(-t * 3.0);
            double click = (t < 0.006) ? frand() * exp(-t * 500.0) * 0.5 : 0.0;
            b[i] = (float)softclip(2.2 * body + click);
        }
        break;
    }
    case SND_SNARE: {
        double hp = 0.0, prev = 0.0;
        for (int i = 0; i < n; i++) {
            t = (double)i / SAMPLE_RATE;
            double x = frand();
            hp = 0.80 * (hp + x - prev);
            prev = x;

            double noise = hp * exp(-t * 17.0);
            double tone = (sin(TWO_PI * 185.0 * t) * 0.55 +
                           sin(TWO_PI * 330.0 * t) * 0.25) * exp(-t * 22.0);
            double click = (t < 0.004) ? frand() * exp(-t * 350.0) * 0.4 : 0.0;
            b[i] = (float)softclip(noise * 1.2 + tone + click);
        }
        break;
    }
    case SND_HAT:
        gen_hat(b, n, 65.0);
        break;
    case SND_OPENHAT:
        gen_hat(b, n, 6.0);
        break;
    case SND_TOM1:
        gen_tom(b, n, 190.0);
        break;
    case SND_TOM2:
        gen_tom(b, n, 150.0);
        break;
    case SND_TOM3:
        gen_tom(b, n, 112.0);
        break;
    case SND_CRASH: {
        double hp = 0.0, prev = 0.0;
        for (int i = 0; i < n; i++) {
            t = (double)i / SAMPLE_RATE;
            double x = frand();
            hp = 0.70 * (hp + x - prev);
            prev = x;

            double noise = hp * exp(-t * 2.2);
            double metal = (sin(TWO_PI * 3100.0 * t) +
                            sin(TWO_PI * 4700.0 * t) * 0.7 +
                            sin(TWO_PI * 6800.0 * t) * 0.5) * 0.12 * exp(-t * 1.8);
            double transient = (t < 0.010) ? frand() * exp(-t * 200.0) * 0.5 : 0.0;
            b[i] = (float)softclip(noise * 0.9 + metal + transient);
        }
        break;
    }
    case SND_RIDE: {
        double hp = 0.0, prev = 0.0;
        for (int i = 0; i < n; i++) {
            t = (double)i / SAMPLE_RATE;
            double x = frand();
            hp = 0.80 * (hp + x - prev);
            prev = x;

            double metal = (sin(TWO_PI * 2200.0 * t) * 0.60 +
                            sin(TWO_PI * 3300.0 * t) * 0.50 +
                            sin(TWO_PI * 5100.0 * t) * 0.35 +
                            sin(TWO_PI * 7300.0 * t) * 0.25) * exp(-t * 1.9) * 0.35;
            metal *= 0.70 + 0.30 * sin(TWO_PI * 11.0 * t);
            double noise = hp * exp(-t * 3.5) * 0.15;
            b[i] = (float)softclip(metal + noise);
        }
        break;
    }
    case SND_CLAP: {
        static const double bursts[4] = { 0.0, 0.011, 0.023, 0.035 };
        double hp = 0.0, prev = 0.0;

        for (int i = 0; i < n; i++) {
            t = (double)i / SAMPLE_RATE;
            double x = frand();
            hp = 0.85 * (hp + x - prev);
            prev = x;

            double env = 0.0;
            for (int k = 0; k < 4; k++) {
                if (t >= bursts[k])
                    env += exp(-(t - bursts[k]) * 130.0);
            }
            double tail = exp(-t * 9.5) * 0.18;
            b[i] = (float)softclip(hp * (env * 0.75 + tail) * 1.4);
        }
        break;
    }
    case SND_COWBELL: {
        for (int i = 0; i < n; i++) {
            t = (double)i / SAMPLE_RATE;
            double s1 = tanh(5.0 * sin(TWO_PI * 540.0 * t));
            double s2 = tanh(5.0 * sin(TWO_PI * 800.0 * t));
            double attack = (t < 0.002) ? t / 0.002 : 1.0;
            double env = exp(-t * 10.0) * attack;
            b[i] = (float)softclip((s1 * 0.45 + s2 * 0.35) * env);
        }
        break;
    }
    case SND_RIM: {
        for (int i = 0; i < n; i++) {
            t = (double)i / SAMPLE_RATE;
            double env = exp(-t * 75.0);
            b[i] = (float)softclip((frand() * 0.8 + sin(TWO_PI * 1750.0 * t) * 0.7) * env);
        }
        break;
    }
    case SND_SHAKER: {
        double hp = 0.0, prev = 0.0;
        for (int i = 0; i < n; i++) {
            t = (double)i / SAMPLE_RATE;
            double x = frand();
            hp = 0.75 * (hp + x - prev);
            prev = x;
            double env = (1.0 - exp(-t * 300.0)) * exp(-t * 26.0);
            b[i] = (float)softclip(hp * env * 1.6);
        }
        break;
    }
    case SND_CONGA: {
        double phase = 0.0;
        for (int i = 0; i < n; i++) {
            t = (double)i / SAMPLE_RATE;
            double f = 190.0 + 90.0 * exp(-t * 25.0);
            phase += TWO_PI * f / SAMPLE_RATE;
            double body = sin(phase) * exp(-t * 7.5);
            double over = sin(phase * 2.0) * 0.20 * exp(-t * 12.0);
            double click = (t < 0.004) ? frand() * exp(-t * 300.0) * 0.3 : 0.0;
            b[i] = (float)softclip(1.5 * body + over + click);
        }
        break;
    }
    case SND_TIMBAL: {
        double phase = 0.0;
        for (int i = 0; i < n; i++) {
            t = (double)i / SAMPLE_RATE;
            double f = 380.0 + 80.0 * exp(-t * 30.0);
            phase += TWO_PI * f / SAMPLE_RATE;
            double body = sin(phase) * exp(-t * 12.0);
            double over = sin(phase * 2.0) * 0.15 * exp(-t * 18.0);
            double metal = sin(TWO_PI * 2500.0 * t) * 0.10 * exp(-t * 30.0);
            double click = (t < 0.003) ? frand() * exp(-t * 400.0) * 0.35 : 0.0;
            b[i] = (float)softclip(1.5 * body + over + metal + click);
        }
        break;
    }
    }
}

static void normalize_sound(float *b, int n, double gain)
{
    double peak = 0.0;

    for (int i = 0; i < n; i++) {
        double a = fabs(b[i]);
        if (a > peak)
            peak = a;
    }

    if (peak < 1e-9)
        return;

    double scale = (0.92 * gain) / peak;
    for (int i = 0; i < n; i++)
        b[i] = (float)(b[i] * scale);
}

static void put_u16(guint8 *p, guint16 v)
{
    p[0] = (guint8)(v & 0xff);
    p[1] = (guint8)((v >> 8) & 0xff);
}

static void put_u32(guint8 *p, guint32 v)
{
    p[0] = (guint8)(v & 0xff);
    p[1] = (guint8)((v >> 8) & 0xff);
    p[2] = (guint8)((v >> 16) & 0xff);
    p[3] = (guint8)((v >> 24) & 0xff);
}

static Mix_Chunk *chunk_from_mono(const float *mono, int n)
{
    int data_bytes = n * 4; /* 2 canales x 16 bits */
    int total = 44 + data_bytes;
    guint8 *wav = g_malloc0((gsize)total);

    memcpy(wav, "RIFF", 4);
    put_u32(wav + 4, (guint32)(total - 8));
    memcpy(wav + 8, "WAVEfmt ", 8);
    put_u32(wav + 16, 16);
    put_u16(wav + 20, 1);                        /* PCM */
    put_u16(wav + 22, 2);                        /* estéreo */
    put_u32(wav + 24, SAMPLE_RATE);
    put_u32(wav + 28, SAMPLE_RATE * 4);          /* byte rate */
    put_u16(wav + 32, 4);                        /* block align */
    put_u16(wav + 34, 16);                       /* bits por muestra */
    memcpy(wav + 36, "data", 4);
    put_u32(wav + 40, (guint32)data_bytes);

    for (int i = 0; i < n; i++) {
        double s = mono[i];
        if (s > 1.0)
            s = 1.0;
        if (s < -1.0)
            s = -1.0;

        gint16 v = (gint16)lrint(s * 32767.0);
        int off = 44 + i * 4;
        wav[off + 0] = (guint8)(v & 0xff);
        wav[off + 1] = (guint8)((v >> 8) & 0xff);
        wav[off + 2] = (guint8)(v & 0xff);
        wav[off + 3] = (guint8)((v >> 8) & 0xff);
    }

    SDL_RWops *rw = SDL_RWFromConstMem(wav, total);
    if (rw == NULL) {
        g_printerr("SDL_RWFromConstMem: %s\n", SDL_GetError());
        g_free(wav);
        return NULL;
    }

    Mix_Chunk *chunk = Mix_LoadWAV_RW(rw, 1);
    if (chunk == NULL)
        g_printerr("Mix_LoadWAV_RW: %s\n", SDL_GetError());

    g_free(wav);
    return chunk;
}

static gboolean audio_init(void)
{
    if (SDL_Init(SDL_INIT_AUDIO) != 0) {
        g_printerr("No se pudo iniciar SDL: %s\n", SDL_GetError());
        return FALSE;
    }
    app.sdl_initialized = TRUE;

    if (Mix_OpenAudio(SAMPLE_RATE, AUDIO_S16SYS, 2, 512) != 0) {
        g_printerr("No se pudo abrir el dispositivo de audio: %s\n", Mix_GetError());
        return FALSE;
    }
    app.mix_opened = TRUE;

    Mix_AllocateChannels(32);
    Mix_Volume(-1, app.volume * MIX_MAX_VOLUME / 100);
    app.audio_ready = TRUE;
    return TRUE;
}

static void load_sounds(void)
{
    if (!app.audio_ready)
        return;

    for (int i = 0; i < NUM_PADS; i++) {
        SoundId id = pad_defs[i].sound;
        int n = (int)(sound_duration(id) * SAMPLE_RATE);
        float *mono = g_malloc0(sizeof(float) * (gsize)n);

        gen_sound(id, mono, n);
        normalize_sound(mono, n, sound_gain(id));
        app.pads[i].chunk = chunk_from_mono(mono, n);
        g_free(mono);
    }
}

static void audio_cleanup(void)
{
    for (int i = 0; i < NUM_PADS; i++) {
        if (app.pads[i].chunk != NULL) {
            Mix_FreeChunk(app.pads[i].chunk);
            app.pads[i].chunk = NULL;
        }
    }

    if (app.mix_opened) {
        Mix_CloseAudio();
        app.mix_opened = FALSE;
    }
    if (app.sdl_initialized) {
        Mix_Quit();
        SDL_Quit();
        app.sdl_initialized = FALSE;
    }
    app.audio_ready = FALSE;
}

/* ------------------------------------------------------------------ */
/* Interfaz: estado, pads y configuración de teclas                   */
/* ------------------------------------------------------------------ */

static void set_status(const char *text)
{
    if (app.status != NULL)
        gtk_label_set_text(GTK_LABEL(app.status), text);
}

static void refresh_key_label(int index)
{
    Pad *pad = &app.pads[index];
    char *key_text;
    char *tip;

    if (pad->key_label == NULL)
        return;

    key_text = key_display_name(pad->keyval);
    gtk_label_set_text(GTK_LABEL(pad->key_label), key_text);

    tip = g_strdup_printf("%s\nTecla: %s\nClic: tocar · Clic derecho: cambiar tecla",
                          pad_defs[index].title, key_text);
    gtk_widget_set_tooltip_text(pad->button, tip);

    g_free(tip);
    g_free(key_text);
}

static gboolean flash_off(gpointer data)
{
    int index = GPOINTER_TO_INT(data);
    Pad *pad = &app.pads[index];

    pad->flash_source = 0;
    if (pad->button != NULL) {
        GtkStyleContext *ctx = gtk_widget_get_style_context(pad->button);
        gtk_style_context_remove_class(ctx, "hit");
    }
    return G_SOURCE_REMOVE;
}

static void flash_pad(int index)
{
    Pad *pad = &app.pads[index];
    GtkStyleContext *ctx;

    if (pad->button == NULL)
        return;

    if (pad->flash_source != 0) {
        g_source_remove(pad->flash_source);
        pad->flash_source = 0;
    }

    ctx = gtk_widget_get_style_context(pad->button);
    gtk_style_context_add_class(ctx, "hit");
    pad->flash_source = g_timeout_add(130, flash_off, GINT_TO_POINTER(index));
}

static void play_pad(int index)
{
    Pad *pad;
    char *key_text;
    char *message;

    if (index < 0 || index >= NUM_PADS)
        return;

    pad = &app.pads[index];

    if (pad->chunk != NULL)
        Mix_PlayChannel(-1, pad->chunk, 0);

    flash_pad(index);

    key_text = key_display_name(pad->keyval);
    if (app.audio_ready)
        message = g_strdup_printf("▶  %s  ·  %s", pad_defs[index].title, key_text);
    else
        message = g_strdup_printf("%s  ·  %s  (audio no disponible)",
                                  pad_defs[index].title, key_text);

    set_status(message);
    g_free(message);
    g_free(key_text);
}

static void assign_key(int index, guint keyval)
{
    int conflict = -1;
    guint old_keyval;
    char *key_text;
    char *message;

    if (index < 0 || index >= NUM_PADS)
        return;

    old_keyval = app.pads[index].keyval;

    if (keyval != 0) {
        for (int i = 0; i < NUM_PADS; i++) {
            if (i != index && app.pads[i].keyval == keyval) {
                conflict = i;
                break;
            }
        }
    }

    app.pads[index].keyval = keyval;

    if (conflict >= 0) {
        app.pads[conflict].keyval = old_keyval;
        refresh_key_label(conflict);
    }

    refresh_key_label(index);
    save_config();
    g_hash_table_remove_all(app.pressed);

    key_text = key_display_name(keyval);
    if (keyval == 0)
        message = g_strdup_printf("%s sigue sin tecla asignada.", pad_defs[index].title);
    else if (conflict >= 0)
        message = g_strdup_printf("%s → %s  (intercambiada con %s).",
                                  pad_defs[index].title, key_text,
                                  pad_defs[conflict].title);
    else
        message = g_strdup_printf("%s → %s.", pad_defs[index].title, key_text);

    set_status(message);
    g_free(message);
    g_free(key_text);
}

static gboolean on_capture_key(GtkWidget *widget, GdkEventKey *event, gpointer data)
{
    (void)data;

    if (capture_pad < 0)
        return FALSE;

    if (event->keyval == GDK_KEY_Escape) {
        gtk_dialog_response(GTK_DIALOG(widget), GTK_RESPONSE_CANCEL);
        return TRUE;
    }

    if (event->keyval == GDK_KEY_Delete) {
        assign_key(capture_pad, 0);
        gtk_dialog_response(GTK_DIALOG(widget), GTK_RESPONSE_OK);
        return TRUE;
    }

    if (is_modifier_key(event->keyval)) {
        if (app.capture_warning != NULL) {
            gtk_label_set_text(GTK_LABEL(app.capture_warning),
                               "Esa es una tecla modificadora. Pulsa otra tecla.");
            gtk_widget_show(app.capture_warning);
        }
        return TRUE;
    }

    guint keyval = normalize_key(event->keyval);
    if (keyval == 0)
        return TRUE;

    assign_key(capture_pad, keyval);
    gtk_dialog_response(GTK_DIALOG(widget), GTK_RESPONSE_OK);
    return TRUE;
}

static void open_assign_dialog(int index)
{
    GtkWidget *dialog;
    GtkWidget *area;
    GtkWidget *box;
    GtkWidget *heading;
    GtkWidget *title;
    GtkWidget *hint;
    GtkWidget *cancel;

    if (index < 0 || index >= NUM_PADS)
        return;

    if (capture_dialog != NULL) {
        gtk_window_present(GTK_WINDOW(capture_dialog));
        return;
    }

    capture_pad = index;

    dialog = gtk_dialog_new_with_buttons("Asignar tecla",
                                         GTK_WINDOW(app.window),
                                         GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
                                         "Cancelar", GTK_RESPONSE_CANCEL,
                                         NULL);
    gtk_window_set_resizable(GTK_WINDOW(dialog), FALSE);
    gtk_window_set_icon_name(GTK_WINDOW(dialog), "input-keyboard");

    area = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(box, 30);
    gtk_widget_set_margin_end(box, 30);
    gtk_widget_set_margin_top(box, 24);
    gtk_widget_set_margin_bottom(box, 12);
    gtk_box_pack_start(GTK_BOX(area), box, TRUE, TRUE, 0);

    heading = gtk_label_new("Pulsa una tecla para:");
    gtk_style_context_add_class(gtk_widget_get_style_context(heading), "capture-heading");
    gtk_label_set_xalign(GTK_LABEL(heading), 0.5);
    gtk_box_pack_start(GTK_BOX(box), heading, FALSE, FALSE, 0);

    title = gtk_label_new(pad_defs[index].title);
    gtk_style_context_add_class(gtk_widget_get_style_context(title), "capture-title");
    gtk_label_set_xalign(GTK_LABEL(title), 0.5);
    gtk_box_pack_start(GTK_BOX(box), title, FALSE, FALSE, 0);

    hint = gtk_label_new("Esc cancela  ·  Supr elimina la asignación");
    gtk_style_context_add_class(gtk_widget_get_style_context(hint), "capture-hint");
    gtk_label_set_xalign(GTK_LABEL(hint), 0.5);
    gtk_box_pack_start(GTK_BOX(box), hint, FALSE, FALSE, 0);

    app.capture_warning = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.capture_warning),
                                "capture-warning");
    gtk_label_set_xalign(GTK_LABEL(app.capture_warning), 0.5);
    gtk_widget_set_no_show_all(app.capture_warning, TRUE);
    gtk_box_pack_start(GTK_BOX(box), app.capture_warning, FALSE, FALSE, 0);

    cancel = gtk_dialog_get_widget_for_response(GTK_DIALOG(dialog), GTK_RESPONSE_CANCEL);
    if (cancel != NULL)
        gtk_widget_set_can_focus(cancel, FALSE);

    capture_dialog = dialog;
    g_signal_connect(dialog, "key-press-event", G_CALLBACK(on_capture_key), NULL);

    gtk_widget_show_all(dialog);
    gtk_widget_hide(app.capture_warning);
    gtk_dialog_run(GTK_DIALOG(dialog));

    gtk_widget_destroy(dialog);
    capture_dialog = NULL;
    app.capture_warning = NULL;
    capture_pad = -1;

    if (app.window != NULL)
        gtk_widget_grab_focus(app.window);
}

static void on_pad_clicked(GtkButton *button, gpointer data)
{
    int index = GPOINTER_TO_INT(data);
    (void)button;

    if (app.config_mode)
        open_assign_dialog(index);
    else
        play_pad(index);
}

static void menu_assign_activate(GtkMenuItem *item, gpointer data)
{
    (void)item;
    open_assign_dialog(GPOINTER_TO_INT(data));
}

static void menu_play_activate(GtkMenuItem *item, gpointer data)
{
    (void)item;
    play_pad(GPOINTER_TO_INT(data));
}

static void menu_clear_activate(GtkMenuItem *item, gpointer data)
{
    (void)item;
    assign_key(GPOINTER_TO_INT(data), 0);
}

static gboolean on_pad_button_press(GtkWidget *widget, GdkEventButton *event, gpointer data)
{
    int index;

    if (event->button != 3)
        return FALSE;

    index = GPOINTER_TO_INT(data);

    GtkWidget *menu = gtk_menu_new();
    GtkWidget *play_item = gtk_menu_item_new_with_label("Reproducir");
    GtkWidget *assign_item = gtk_menu_item_new_with_label("Asignar tecla…");
    GtkWidget *clear_item = gtk_menu_item_new_with_label("Quitar tecla");

    g_signal_connect(play_item, "activate", G_CALLBACK(menu_play_activate), data);
    g_signal_connect(assign_item, "activate", G_CALLBACK(menu_assign_activate), data);
    g_signal_connect(clear_item, "activate", G_CALLBACK(menu_clear_activate), data);

    gtk_menu_shell_append(GTK_MENU_SHELL(menu), play_item);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), assign_item);
    if (app.pads[index].keyval != 0)
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), clear_item);
    else
        gtk_widget_destroy(clear_item);

    gtk_widget_show_all(menu);
    gtk_menu_attach_to_widget(GTK_MENU(menu), widget, NULL);
    g_signal_connect_swapped(menu, "deactivate", G_CALLBACK(gtk_widget_destroy), menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), (GdkEvent *)event);

    return TRUE;
}

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *event, gpointer data)
{
    guint keyval = normalize_key(event->keyval);
    gboolean assigned = FALSE;
    int i;

    (void)widget;
    (void)data;

    if (keyval == 0)
        return FALSE;

    for (i = 0; i < NUM_PADS; i++) {
        if (app.pads[i].keyval == keyval) {
            assigned = TRUE;
            break;
        }
    }

    if (!assigned)
        return FALSE;

    /* Ignorar la repetición automática mientras la tecla sigue pulsada. */
    if (g_hash_table_contains(app.pressed, GUINT_TO_POINTER(keyval)))
        return TRUE;

    g_hash_table_add(app.pressed, GUINT_TO_POINTER(keyval));

    for (i = 0; i < NUM_PADS; i++) {
        if (app.pads[i].keyval == keyval)
            play_pad(i);
    }

    return TRUE;
}

static gboolean on_key_release(GtkWidget *widget, GdkEventKey *event, gpointer data)
{
    guint keyval = normalize_key(event->keyval);

    (void)widget;
    (void)data;

    if (keyval != 0)
        g_hash_table_remove(app.pressed, GUINT_TO_POINTER(keyval));

    return FALSE;
}

static gboolean on_focus_out(GtkWidget *widget, GdkEventFocus *event, gpointer data)
{
    (void)widget;
    (void)event;
    (void)data;

    g_hash_table_remove_all(app.pressed);
    return FALSE;
}

static void on_config_toggled(GtkToggleButton *button, gpointer data)
{
    (void)data;

    app.config_mode = gtk_toggle_button_get_active(button);

    if (app.config_mode)
        set_status("Modo configuración: haz clic en un pad y pulsa la tecla que quieras asignarle.");
    else
        set_status("Modo reproducción: pulsa las teclas o haz clic en los pads.");
}

static void on_reset_clicked(GtkButton *button, gpointer data)
{
    GtkWidget *dialog;
    GtkWidget *area;
    GtkWidget *box;
    GtkWidget *label;
    GtkWidget *secondary;
    gint response;

    (void)button;
    (void)data;

    dialog = gtk_dialog_new_with_buttons("Restablecer teclas",
                                         GTK_WINDOW(app.window),
                                         GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
                                         "Cancelar", GTK_RESPONSE_CANCEL,
                                         "Restablecer", GTK_RESPONSE_YES,
                                         NULL);
    gtk_window_set_resizable(GTK_WINDOW(dialog), FALSE);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_CANCEL);

    area = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(box, 24);
    gtk_widget_set_margin_end(box, 24);
    gtk_widget_set_margin_top(box, 20);
    gtk_widget_set_margin_bottom(box, 10);
    gtk_box_pack_start(GTK_BOX(area), box, TRUE, TRUE, 0);

    label = gtk_label_new("¿Restablecer todas las teclas?");
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_box_pack_start(GTK_BOX(box), label, FALSE, FALSE, 0);

    secondary = gtk_label_new("Se asignarán las teclas predeterminadas a los 16 pads.");
    gtk_style_context_add_class(gtk_widget_get_style_context(secondary), "capture-hint");
    gtk_label_set_xalign(GTK_LABEL(secondary), 0.0);
    gtk_box_pack_start(GTK_BOX(box), secondary, FALSE, FALSE, 0);

    gtk_widget_show_all(dialog);
    response = gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);

    if (app.window != NULL)
        gtk_widget_grab_focus(app.window);

    if (response == GTK_RESPONSE_YES) {
        for (int i = 0; i < NUM_PADS; i++) {
            app.pads[i].keyval = key_from_string(pad_defs[i].default_key);
            refresh_key_label(i);
        }
        g_hash_table_remove_all(app.pressed);
        save_config();
        set_status("Teclas restablecidas a los valores predeterminados.");
    }
}

static void on_volume_changed(GtkRange *range, gpointer data)
{
    char *message;

    (void)data;

    app.volume = (int)lround(gtk_range_get_value(range));
    if (app.volume < 0)
        app.volume = 0;
    if (app.volume > 100)
        app.volume = 100;

    if (app.audio_ready)
        Mix_Volume(-1, app.volume * MIX_MAX_VOLUME / 100);

    message = g_strdup_printf("Volumen: %d%%", app.volume);
    set_status(message);
    g_free(message);
}

static gboolean on_volume_button_release(GtkWidget *widget, GdkEventButton *event, gpointer data)
{
    (void)widget;
    (void)event;
    (void)data;

    save_config();
    if (app.window != NULL)
        gtk_widget_grab_focus(app.window);
    return FALSE;
}

static void on_window_destroy(GtkWidget *widget, gpointer data)
{
    (void)widget;
    (void)data;

    save_config();
    gtk_main_quit();
}

/* ------------------------------------------------------------------ */
/* Construcción de la ventana                                         */
/* ------------------------------------------------------------------ */

static void load_css(void)
{
    GtkCssProvider *provider = gtk_css_provider_new();
    GError *error = NULL;

    gtk_css_provider_load_from_data(provider, css_data, -1, &error);
    if (error != NULL) {
        g_printerr("Error en la hoja de estilos: %s\n", error->message);
        g_clear_error(&error);
    }

    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    g_object_unref(provider);
}

static GtkWidget *create_pad_button(int index)
{
    Pad *pad = &app.pads[index];
    GtkWidget *button = gtk_button_new();
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 7);
    GtkWidget *name = gtk_label_new(pad_defs[index].title);
    GtkWidget *key = gtk_label_new(NULL);
    GtkStyleContext *ctx;
    char group_class[8];

    ctx = gtk_widget_get_style_context(button);
    gtk_style_context_add_class(ctx, "pad");
    g_snprintf(group_class, sizeof(group_class), "g%d", pad_defs[index].group);
    gtk_style_context_add_class(ctx, group_class);

    gtk_widget_set_hexpand(button, TRUE);
    gtk_widget_set_vexpand(button, TRUE);
    gtk_widget_set_size_request(button, 145, 105);
    gtk_widget_set_can_focus(button, FALSE);

    gtk_widget_set_valign(vbox, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(vbox, GTK_ALIGN_CENTER);

    gtk_style_context_add_class(gtk_widget_get_style_context(name), "pad-name");
    gtk_label_set_xalign(GTK_LABEL(name), 0.5);
    gtk_label_set_justify(GTK_LABEL(name), GTK_JUSTIFY_CENTER);
    gtk_label_set_max_width_chars(GTK_LABEL(name), 18);
    gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);

    gtk_style_context_add_class(gtk_widget_get_style_context(key), "keycap");
    gtk_label_set_xalign(GTK_LABEL(key), 0.5);
    gtk_label_set_max_width_chars(GTK_LABEL(key), 11);
    gtk_label_set_ellipsize(GTK_LABEL(key), PANGO_ELLIPSIZE_END);

    gtk_box_pack_start(GTK_BOX(vbox), name, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), key, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(button), vbox);

    pad->button = button;
    pad->name_label = name;
    pad->key_label = key;

    g_signal_connect(button, "clicked", G_CALLBACK(on_pad_clicked),
                     GINT_TO_POINTER(index));
    g_signal_connect(button, "button-press-event", G_CALLBACK(on_pad_button_press),
                     GINT_TO_POINTER(index));

    refresh_key_label(index);
    return button;
}

static void build_ui(void)
{
    GtkWidget *header;
    GtkWidget *volume_box;
    GtkWidget *volume_icon;
    GtkWidget *root;
    GtkWidget *grid;
    GtkWidget *separator;
    GtkWidget *bar;
    GtkWidget *hint;

    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(app.window), "Bateria");
    gtk_window_set_default_size(GTK_WINDOW(app.window), 860, 600);
    gtk_widget_set_size_request(app.window, 720, 540);
    gtk_window_set_position(GTK_WINDOW(app.window), GTK_WIN_POS_CENTER);
    gtk_window_set_icon_name(GTK_WINDOW(app.window), "audio-x-generic");
    gtk_widget_set_can_focus(app.window, TRUE);

    g_signal_connect(app.window, "destroy", G_CALLBACK(on_window_destroy), NULL);
    g_signal_connect(app.window, "key-press-event", G_CALLBACK(on_key_press), NULL);
    g_signal_connect(app.window, "key-release-event", G_CALLBACK(on_key_release), NULL);
    g_signal_connect(app.window, "focus-out-event", G_CALLBACK(on_focus_out), NULL);

    header = gtk_header_bar_new();
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header), TRUE);
    gtk_header_bar_set_title(GTK_HEADER_BAR(header), "Bateria");
    gtk_header_bar_set_subtitle(GTK_HEADER_BAR(header), "Caja de ritmos · teclas configurables");
    gtk_header_bar_set_has_subtitle(GTK_HEADER_BAR(header), TRUE);
    gtk_window_set_titlebar(GTK_WINDOW(app.window), header);

    volume_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_valign(volume_box, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_end(volume_box, 4);

    volume_icon = gtk_image_new_from_icon_name("audio-volume-medium-symbolic",
                                               GTK_ICON_SIZE_BUTTON);
    gtk_widget_set_tooltip_text(volume_icon, "Volumen general");
    gtk_box_pack_start(GTK_BOX(volume_box), volume_icon, FALSE, FALSE, 0);

    app.volume_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);
    gtk_scale_set_draw_value(GTK_SCALE(app.volume_scale), FALSE);
    gtk_widget_set_size_request(app.volume_scale, 105, -1);
    gtk_widget_set_valign(app.volume_scale, GTK_ALIGN_CENTER);
    gtk_widget_set_can_focus(app.volume_scale, FALSE);
    gtk_widget_set_tooltip_text(app.volume_scale, "Volumen general");
    gtk_range_set_value(GTK_RANGE(app.volume_scale), app.volume);
    g_signal_connect(app.volume_scale, "value-changed",
                     G_CALLBACK(on_volume_changed), NULL);
    g_signal_connect(app.volume_scale, "button-release-event",
                     G_CALLBACK(on_volume_button_release), NULL);
    gtk_box_pack_start(GTK_BOX(volume_box), app.volume_scale, TRUE, TRUE, 0);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), volume_box);

    app.config_toggle = gtk_toggle_button_new_with_label("Configurar teclas");
    gtk_widget_set_can_focus(app.config_toggle, FALSE);
    gtk_widget_set_valign(app.config_toggle, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(app.config_toggle,
                                "Actívalo y haz clic en un pad para asignarle una tecla");
    g_signal_connect(app.config_toggle, "toggled",
                     G_CALLBACK(on_config_toggled), NULL);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), app.config_toggle);

    app.reset_button = gtk_button_new_with_label("Restablecer");
    gtk_widget_set_can_focus(app.reset_button, FALSE);
    gtk_widget_set_valign(app.reset_button, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(app.reset_button, "Recuperar las teclas predeterminadas");
    g_signal_connect(app.reset_button, "clicked",
                     G_CALLBACK(on_reset_clicked), NULL);
    gtk_header_bar_pack_end(GTK_HEADER_BAR(header), app.reset_button);

    root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(app.window), root);

    grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_row_homogeneous(GTK_GRID(grid), TRUE);
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
    gtk_widget_set_margin_start(grid, 18);
    gtk_widget_set_margin_end(grid, 18);
    gtk_widget_set_margin_top(grid, 18);
    gtk_widget_set_margin_bottom(grid, 16);
    gtk_style_context_add_class(gtk_widget_get_style_context(grid), "pad-grid");
    gtk_box_pack_start(GTK_BOX(root), grid, TRUE, TRUE, 0);

    for (int i = 0; i < NUM_PADS; i++) {
        GtkWidget *pad_button = create_pad_button(i);
        gtk_grid_attach(GTK_GRID(grid), pad_button, i % 4, i / 4, 1, 1);
    }

    separator = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_box_pack_start(GTK_BOX(root), separator, FALSE, FALSE, 0);

    bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_style_context_add_class(gtk_widget_get_style_context(bar), "statusbar");
    gtk_box_pack_start(GTK_BOX(root), bar, FALSE, FALSE, 0);

    app.status = gtk_label_new("Listo.");
    gtk_style_context_add_class(gtk_widget_get_style_context(app.status), "status");
    gtk_label_set_xalign(GTK_LABEL(app.status), 0.0);
    gtk_label_set_ellipsize(GTK_LABEL(app.status), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(app.status, TRUE);
    gtk_box_pack_start(GTK_BOX(bar), app.status, TRUE, TRUE, 0);

    hint = gtk_label_new("Clic: tocar  ·  Clic derecho: configurar tecla");
    gtk_style_context_add_class(gtk_widget_get_style_context(hint), "hint");
    gtk_label_set_xalign(GTK_LABEL(hint), 1.0);
    gtk_box_pack_end(GTK_BOX(bar), hint, FALSE, FALSE, 0);
}

int main(int argc, char *argv[])
{
    setlocale(LC_ALL, "");
    g_set_application_name("Bateria");
    g_set_prgname("bateria");

    gtk_init(&argc, &argv);

    memset(&app, 0, sizeof(app));
    app.volume = DEFAULT_VOLUME;
    app.pressed = g_hash_table_new(g_direct_hash, g_direct_equal);

    config_init();
    load_config();
    load_css();
    build_ui();

    if (audio_init()) {
        load_sounds();
        set_status("Listo. Pulsa una tecla o haz clic en los pads · Clic derecho: cambiar tecla.");
    } else {
        set_status("Audio no disponible: la interfaz funciona, pero no se oirán los pads.");
    }

    gtk_widget_show_all(app.window);
    gtk_widget_grab_focus(app.window);

    gtk_main();

    save_config();
    audio_cleanup();
    g_hash_table_destroy(app.pressed);
    g_free(app.config_path);

    return 0;
}

