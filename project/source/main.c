#include <3ds.h>
#include <stdio.h>
#include <math.h>
#include <stdbool.h>

typedef struct {
    float x, y, z;
    float vx, vy, vz;
    float gx, gy, gz;
} Player;

typedef enum {
    CH_INTRO = 0,
    CH_REACH_RESIDENT,
    CH_RESIDENT_DIALOGUE,
    CH_GRAVITY_TRIAL,
    CH_GRAVITY_DIALOGUE,
    CH_KICK_TRIAL,
    CH_END_DIALOGUE,
    CH_COMPLETE
} ChapterState;

static Player player = {0};
static bool gravity_mode = false;
static bool grounded = true;
static int frame_count = 0;
static int dialogue_index = 0;
static ChapterState chapter = CH_INTRO;
static const float NORMAL_GRAVITY = -0.018f;
static const float GRAVITY_ACCEL = 0.0018f;
static const float MOVE_ACCEL = 0.000018f;
static const float MAX_SPEED = 0.055f;

typedef struct {
    const char *speaker;
    const char *line;
} Dialogue;

static const Dialogue intro_dialogue[] = {
    {"KAT", "Ugh... ¿Dónde estoy?"},
    {"KAT", "Esta ciudad parece flotar sobre las nubes."},
    {"DUSTY", "*Miau*"},
    {"KAT", "¿Tú también estás perdido? Bueno, vamos a explorar."}
};

static const Dialogue resident_dialogue[] = {
    {"VECINA", "¡Oye! ¿Puedes ayudarme? La calle quedó bloqueada."},
    {"KAT", "No sé muy bien qué está pasando, pero intentaré ayudar."},
    {"VECINA", "Hay una plataforma al otro lado. Quizás puedas llegar usando esa extraña gravedad."},
    {"KAT", "¿Gravedad...? Supongo que no pierdo nada con probar."}
};

static const Dialogue gravity_dialogue[] = {
    {"KAT", "¡Puedo cambiar hacia dónde me atrae la gravedad!"},
    {"DUSTY", "*Miau!*"},
    {"KAT", "De acuerdo, compañero. Veamos qué más podemos hacer."}
};

static const Dialogue ending_dialogue[] = {
    {"VECINA", "¡Lo lograste! Nos has abierto el camino."},
    {"KAT", "Todavía no entiendo mis poderes, pero puedo usarlos para ayudar."},
    {"KAT", "Será mejor que siga explorando esta ciudad."},
    {"SISTEMA", "CAPÍTULO 1: COMPLETADO"}
};

static float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void normalize_gravity(float x, float y, float z) {
    float len = sqrtf(x*x + y*y + z*z);
    if (len < 0.001f) return;
    player.gx = x / len;
    player.gy = y / len;
    player.gz = z / len;
}

static void choose_touch_gravity(const touchPosition *touch) {
    // La pantalla tactil selecciona una direccion sobre el plano X/Z.
    float nx = ((float)touch->px / 160.0f) - 1.0f;
    float nz = ((float)touch->py / 120.0f) - 1.0f;
    normalize_gravity(nx, -0.25f, nz);
}

static void update_player(const circlePosition *pad, u32 held, u32 down) {
    const float input_x = clampf((float)pad->dx / 156.0f, -1.0f, 1.0f);
    const float input_z = clampf((float)pad->dy / 156.0f, -1.0f, 1.0f);

    if (down & KEY_X) gravity_mode = !gravity_mode;

    if (held & KEY_TOUCH) {
        touchPosition touch;
        hidTouchRead(&touch);
        choose_touch_gravity(&touch);
    }

    if (down & KEY_B) {
        // Impulso de prueba tipo Gravity Kick.
        player.vx += -player.gx * 0.24f;
        player.vy += -player.gy * 0.24f;
        player.vz += -player.gz * 0.24f;
        grounded = false;
    }

    player.vx += input_x * MOVE_ACCEL;
    player.vz -= input_z * MOVE_ACCEL;

    float speed = sqrtf(player.vx*player.vx + player.vy*player.vy + player.vz*player.vz);
    if (speed > MAX_SPEED) {
        float s = MAX_SPEED / speed;
        player.vx *= s; player.vy *= s; player.vz *= s;
    }

    if (gravity_mode) {
        player.vx += player.gx * GRAVITY_ACCEL;
        player.vy += player.gy * GRAVITY_ACCEL;
        player.vz += player.gz * GRAVITY_ACCEL;
    } else {
        player.vy += NORMAL_GRAVITY;
    }

    player.x += player.vx;
    player.y += player.vy;
    player.z += player.vz;

    // Colision provisional con el suelo del prototipo.
    if (player.y <= 0.0f) {
        player.y = 0.0f;
        if (player.vy < 0.0f) player.vy = 0.0f;
        grounded = true;
    } else {
        grounded = false;
    }

    player.vx *= 0.985f;
    player.vy *= 0.985f;
    player.vz *= 0.985f;
    frame_count++;
}

static void draw_dialogue(const Dialogue *lines, int count) {
    const Dialogue *d = &lines[dialogue_index];
    consoleClear();
    printf("GRAVITY RUSH 3DS - CAPITULO 1\n");
    printf("================================\n\n");
    printf("       HEKSEVILLE - PRIMER DIA\n\n\n");
    printf("  %s\n", d->speaker);
    printf("  --------------------------------\n\n");
    printf("  \"%s\"\n\n\n", d->line);
    printf("  [A] Continuar\n");
    printf("\n  Dialogo %d / %d", dialogue_index + 1, count);
    printf("\n\n  [START] Salir");
}

static bool advance_dialogue(const Dialogue *lines, int count) {
    (void)lines;
    dialogue_index++;
    if (dialogue_index >= count) {
        dialogue_index = 0;
        return true;
    }
    return false;
}

static void draw_game(const circlePosition *pad, const char *objective) {
    consoleClear();
    printf("GRAVITY RUSH 3DS - CAPITULO 1\n");
    printf("================================\n");
    printf("HEKSEVILLE: PLAZA DE INICIO\n\n");
    printf("OBJETIVO:\n%s\n\n", objective);
    printf("KAT (coordenadas de prueba)\n");
    printf(" X: %7.3f   Y: %7.3f   Z: %7.3f\n", player.x, player.y, player.z);
    printf("Gravedad: %s | Estado: %s\n",
           gravity_mode ? "ALTERADA" : "NORMAL",
           grounded ? "SUELO" : "AIRE");
    printf("Vector: %.2f, %.2f, %.2f\n", player.gx, player.gy, player.gz);
    printf("\nCONTROLES\n");
    printf("Circle Pad: mover a Kat\n");
    printf("X: activar/desactivar gravedad\n");
    printf("B: Gravity Kick de prueba\n");
    printf("Pantalla tactil: elegir direccion\n");
    printf("A: continuar dialogo / interactuar\n");
    printf("START: salir\n");
    printf("\n");
    if (chapter == CH_REACH_RESIDENT)
        printf("Pista: avanza hacia la derecha hasta X > 0.35.");
    else if (chapter == CH_GRAVITY_TRIAL)
        printf("Pista: activa gravedad con X y avanza hasta X > 0.80.");
    else if (chapter == CH_KICK_TRIAL)
        printf("Pista: pulsa B para ejecutar el Gravity Kick.");
    printf("\n\nFrames: %d | Pad: %d, %d", frame_count, pad->dx, pad->dy);
}

int main(void) {
    gfxInitDefault();
    consoleInit(GFX_TOP, NULL);
    player.gx = 0.0f; player.gy = -1.0f; player.gz = 0.0f;

    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown();
        u32 held = hidKeysHeld();
        if (down & KEY_START) break;

        circlePosition pad;
        hidCircleRead(&pad);

        switch (chapter) {
            case CH_INTRO:
                draw_dialogue(intro_dialogue, sizeof(intro_dialogue)/sizeof(intro_dialogue[0]));
                if (down & KEY_A) {
                    if (advance_dialogue(intro_dialogue, sizeof(intro_dialogue)/sizeof(intro_dialogue[0])))
                        chapter = CH_REACH_RESIDENT;
                }
                break;

            case CH_REACH_RESIDENT:
                update_player(&pad, held, down);
                draw_game(&pad, "Encuentra a la vecina en la plaza.");
                if (player.x > 0.35f) chapter = CH_RESIDENT_DIALOGUE;
                break;

            case CH_RESIDENT_DIALOGUE:
                draw_dialogue(resident_dialogue, sizeof(resident_dialogue)/sizeof(resident_dialogue[0]));
                if (down & KEY_A) {
                    if (advance_dialogue(resident_dialogue, sizeof(resident_dialogue)/sizeof(resident_dialogue[0])))
                        chapter = CH_GRAVITY_TRIAL;
                }
                break;

            case CH_GRAVITY_TRIAL:
                update_player(&pad, held, down);
                draw_game(&pad, "Prueba tu nueva habilidad gravitatoria.");
                if (gravity_mode && player.x > 0.80f) {
                    gravity_mode = false;
                    chapter = CH_GRAVITY_DIALOGUE;
                }
                break;

            case CH_GRAVITY_DIALOGUE:
                draw_dialogue(gravity_dialogue, sizeof(gravity_dialogue)/sizeof(gravity_dialogue[0]));
                if (down & KEY_A) {
                    if (advance_dialogue(gravity_dialogue, sizeof(gravity_dialogue)/sizeof(gravity_dialogue[0])))
                        chapter = CH_KICK_TRIAL;
                }
                break;

            case CH_KICK_TRIAL:
                update_player(&pad, held, down);
                draw_game(&pad, "Usa el Gravity Kick para despejar el camino.");
                if (down & KEY_B) chapter = CH_END_DIALOGUE;
                break;

            case CH_END_DIALOGUE:
                draw_dialogue(ending_dialogue, sizeof(ending_dialogue)/sizeof(ending_dialogue[0]));
                if (down & KEY_A) {
                    if (advance_dialogue(ending_dialogue, sizeof(ending_dialogue)/sizeof(ending_dialogue[0])))
                        chapter = CH_COMPLETE;
                }
                break;

            case CH_COMPLETE:
                consoleClear();
                printf("GRAVITY RUSH 3DS\n");
                printf("==============================\n\n");
                printf("CAPITULO 1 COMPLETADO\n\n");
                printf("Has terminado la prueba narrativa.\n");
                printf("Kat y Dusty continuaran explorando\n");
                printf("Hekseville en la siguiente version.\n\n");
                printf("Pulsa A para volver al inicio.\n");
                printf("START para salir.\n");
                if (down & KEY_A) {
                    player = (Player){0};
                    player.gy = -1.0f;
                    gravity_mode = false;
                    chapter = CH_INTRO;
                }
                break;
        }

        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
    }

    gfxExit();
    return 0;
}
