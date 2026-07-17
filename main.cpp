/* =======================================================================
   FREEGLUT MODERN FIGHTING GAME  (main.cpp)  -- EXTENDED BUILD
   =======================================================================
   Lanjutan dari versi sebelumnya. Tetap FreeGLUT + OpenGL Immediate Mode,
   gaya C++98, satu file, kompatibel Dev C++ (Console Application).

   CATATAN JUJUR SOAL SCOPE:
   Spesifikasi lanjutan meminta ~25 sistem besar sekaligus (skeletal anim
   penuh, shop, currency, save/load, level/EXP, achievement, character
   select dengan preview 3/4 putar, AI dengan banyak strategi, dst).
   Membangun semuanya sekaligus di satu file akan mudah menghasilkan kode
   yang "terlihat lengkap" tapi rapuh/tidak sinkron. Jadi build ini fokus
   membuat fondasi yang BENAR-BENAR JALAN untuk tiap sistem inti, dengan
   struktur yang mudah kamu perluas sendiri:

     [SUDAH DIPERDALAM]
       - Model karakter: lebih banyak part (jari sederhana, sarung tangan,
         sepatu, ikat pinggang, pelindung lutut, rambut multi-helai, aura).
       - Skeleton pivot chain dipertahankan & diperluas.
       - Animation blending: setiap pindah state, pose lama disimpan lalu
         di-blend (lerp+easing) ke pose baru selama blendDuration frame,
         supaya transisi tidak "patah".
       - Easing helper (easeOutQuad/easeInOutQuad) dipakai di landing,
         attack, dash.
       - Input buffer + cancel window: attack ringan bisa di-cancel ke
         dash/jump/special pada frame tertentu (bukan cuma combo string).
       - Movement: air control, friction/deceleration darat, double jump,
         air dash (1x), fast-fall (tahan S di udara), short-hop (tap W
         cepat vs W ditahan = lompat lebih tinggi).
       - Physics: knockback melengkung (parabola), ground bounce untuk
         hit berat/super, air drag ringan, corner push tetap ada.
       - Kamera: slow-motion singkat saat Super connect, zoom fokus tetap
         ada, screenshake tetap ada.
       - Efek: hit spark, impact ring, slash streak, ground dust, aura
         energy saat energy penuh, critical flash tetap ada.
       - Meta-progression: Coin, Level/EXP, Shop dengan beberapa skin
         (warna + aura berbeda) yang bisa dibeli & dipakai, save/load ke
         file save.dat (fopen/fwrite biner sederhana), reward setelah
         menang (coin, EXP, combo bonus, perfect bonus).

     [DIBUAT SEBAGAI FONDASI SEDERHANA, BUKAN FULL DEPTH]
       - Character Select: dropdown skin di Shop, bukan layar 3/4 putar
         terpisah (biar tidak menambah state machine besar lagi).
       - Achievement: 5 achievement dasar, dicek & ditampilkan sebagai
         toast, disimpan flag saja (belum ada halaman daftar achievement).
       - AI: ditambah fake-attack (feint), block-punish, mode
         agresif/defensif berbasis rasio HP -- belum "random strategy
         tree" penuh.
       - Wall Jump, air-dash ganda, double-jump tak terbatas: sengaja
         TIDAK dibuat supaya gameplay tetap balance & bisa dites.

   Jika kamu mau, bagian berikutnya (character-select layar penuh,
   achievement page, lebih banyak skin) bisa ditambah berikutnya di atas
   fondasi ini tanpa merombak ulang.
   ======================================================================= */

#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/glut.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/* =======================================================================
   ==================   G L O B A L   V A R I A B L E   ==================
   ======================================================================= */

#define WIN_W            1280
#define WIN_H            720

#define GROUND_Y         120.0f
#define GRAVITY          0.55f
#define AIR_DRAG         0.985f
#define JUMP_FORCE       13.5f
#define SHORTHOP_FORCE   9.0f
#define DOUBLEJUMP_FORCE 11.5f
#define MOVE_SPEED       4.2f
#define RUN_SPEED        6.8f
#define AIR_ACCEL        0.55f
#define GROUND_FRICTION  0.78f
#define DASH_SPEED       15.0f
#define BACKDASH_SPEED   12.5f
#define AIRDASH_SPEED    13.0f
#define FASTFALL_VY      -11.0f

#define PLAYER_W         50.0f
#define PLAYER_H         130.0f

#define ARENA_LEFT       90.0f
#define ARENA_RIGHT      1190.0f

#define MAX_HEALTH       100
#define MAX_ENERGY       100

/* durasi total (frame, ~60fps) untuk tiap jenis serangan */
#define DUR_PLIGHT       16
#define DUR_PHEAVY       26
#define DUR_KLIGHT       20
#define DUR_KHEAVY       30
#define DUR_AIR          18
#define DUR_SPECIAL      34
#define DUR_SUPER        70
#define DUR_HIT          16
#define DUR_GUARDHIT     10
#define DUR_LAND         8
#define DUR_DASH         13
#define DUR_BACKDASH     14
#define DUR_KO           140
#define DUR_WIN          160

#define DMG_PLIGHT       4
#define DMG_PHEAVY       10
#define DMG_KLIGHT       6
#define DMG_KHEAVY       12
#define DMG_AIR          5
#define DMG_FIREBALL     11
#define DMG_UPPERCUT     15
#define DMG_DASHPUNCH     13
#define DMG_SUPER        28

#define ATTACK_RANGE     78.0f
#define HITSTOP_FRAMES   4      /* ~60ms pada 60 FPS */

#define COMBO_WINDOW     22     /* frame toleransi lanjut combo */
#define MOTION_WINDOW    45     /* frame toleransi input motion khusus */
#define CANCEL_WINDOW    6      /* frame di akhir attack yg bisa di-cancel */

#define MAX_PARTICLES    320
#define MAX_DMGNUM       32
#define MAX_AFTERIMG     40
#define MAX_INPUTBUF     16

#define PI               3.14159265f

#define NUM_SKINS        7

#define POSE_BLEND_FRAMES 8   /* durasi default blend antar pose */

/* =======================================================================
   =========================   E N U M   ==================================
   ======================================================================= */

enum GameState
{
    GS_MENU = 0,
    GS_DIFFICULTY,
    GS_CONTROLS,
    GS_CREDITS,
    GS_SHOP,
    GS_FIGHT,
    GS_PAUSE,
    GS_MATCHOVER
};

/* seluruh state animasi karakter sesuai spesifikasi */
enum PlayerAnim
{
    ST_IDLE = 0,
    ST_WALK,
    ST_RUN,
    ST_JUMP,
    ST_FALL,
    ST_LAND,
    ST_CROUCH,
    ST_BLOCK,
    ST_PUNCH_LIGHT,
    ST_PUNCH_HEAVY,
    ST_KICK_LIGHT,
    ST_KICK_HEAVY,
    ST_AIR_ATTACK,
    ST_HIT,
    ST_GUARD_HIT,
    ST_DASH,
    ST_BACK_DASH,
    ST_AIR_DASH,
    ST_SPECIAL,
    ST_SUPER,
    ST_WIN,
    ST_LOSE,
    ST_KO
};

enum RoundPhase
{
    RP_READY = 0,
    RP_FIGHT,
    RP_FIGHTING,
    RP_KO,
    RP_ROUNDEND,
    RP_MATCHEND
};

enum ParticleType
{
    PT_SPARK = 0,
    PT_DUST,
    PT_FIRE,
    PT_EXPLOSION,
    PT_BLOCKSPARK,
    PT_GLOW,
    PT_RING,      /* impact ring, membesar & memudar */
    PT_SLASH,     /* garis tebal cepat, dipakai heavy/special */
    PT_AURA       /* partikel mengambang di sekitar badan saat energy full */
};

/* =======================================================================
   =========================   S T R U C T   ===============================
   ======================================================================= */

/* sudut-sudut sendi hasil interpolasi sinus, dipakai sistem pivot
   (IK sederhana: forward-kinematics berantai lewat glPushMatrix) */
struct AnimPose
{
    float headTilt;
    float bodyLean;
    float bodyBob;
    float bodyTwist;   /* rotasi pinggang terhadap dada, untuk punch/kick */
    float hairSway;
    float armUpperL, armLowerL;
    float armUpperR, armLowerR;
    float handGripL, handGripR;   /* buka/kepal jari sederhana */
    float legUpperL, legLowerL;
    float legUpperR, legLowerR;
    float footTiltL, footTiltR;
    float squash;       /* 1.0 = normal, <1 = squash, >1 = stretch */
};

/* satu event tombol yang direkam untuk deteksi combo & special move */
struct InputEvent
{
    char code;   /* 'A','D','S','W','J','K','U','I','L',' ' */
    int  frame;  /* frame global saat tombol ditekan */
};

struct Player
{
    float x, y;
    float vx, vy;
    float width, height;

    int   state;
    int   prevState;
    int   frame;          /* umur frame di dalam state saat ini */
    int   facing;         /* 1 = hadap kanan, -1 = hadap kiri   */

    int   health;
    float displayHealth;  /* untuk animasi bar HP yang meluncur halus */
    int   energy;
    float displayEnergy;

    int   attackTimer;    /* sisa durasi state serangan aktif   */
    int   hitTimer;       /* sisa durasi stun setelah kena hit  */
    int   landTimer;

    int   cdLight, cdHeavy, cdKickL, cdKickH;   /* cooldown normal move */
    int   cdFireball, cdUppercut, cdDashPunch;  /* cooldown special     */

    bool  isBlocking;
    bool  isCrouching;
    bool  isAirborne;
    bool  hasHitThisAttack;
    bool  isKO;
    bool  isWinner;
    bool  tookNoDamage;     /* buat deteksi "perfect" */

    int   comboStep;          /* 0=none,1=J,2=JJ,3=JJJ, dst */
    int   comboTimer;
    int   comboHitCount;      /* jumlah hit combo yg kena ke lawan */
    int   comboDisplayTimer;

    InputEvent inputBuf[MAX_INPUTBUF];
    int   inputBufCount;

    bool  isDashing;
    bool  isBackDashing;
    bool  isAirDashing;
    int   dashTimer;
    int   dashCooldown;
    int   jumpsUsed;     /* 0 = belum lompat, 1 = sudah lompat sekali (izinkan 1x double jump) */
    bool  airDashUsed;
    bool  fastFalling;
    int   wJumpHoldFrames; /* dipakai bedakan short-hop vs long jump */

    int   roundWins;
    char  name[16];

    int   aiLevel;    /* 0 = manusia, 1 easy, 2 normal, 3 hard */
    int   aiThinkTimer;
    int   aiJumpTimer;
    bool  aiAggroMode;

    /* --- animasi & blending --- */
    AnimPose pose;
    AnimPose blendFrom;
    int      blendTimer;
    int      blendDuration;

    /* --- knockback melengkung --- */
    bool  inKnockback;
    float kbVx, kbVy;

    int   skinId;
    float r, g, b;     /* warna baju utama (di-override skin) */
};

struct Particle
{
    int   type;
    float x, y;
    float vx, vy;
    float life;      /* 1.0 -> 0.0 */
    float size;
    float rr, gg, bb;
    float angle;     /* dipakai PT_SLASH */
    bool  active;
};

struct DamageNumber
{
    float x, y, vy;
    float life;
    int   value;
    bool  isCritical;
    bool  active;
};

struct AfterImage
{
    float x, y;
    int   facing;
    float r, g, b;
    float alpha;
    bool  active;
};

struct SkinDef
{
    const char *name;
    float r, g, b;      /* warna baju utama   */
    float auraR, auraG, auraB;
    int   cost;
};

struct Toast
{
    char  text[48];
    int   life;
    bool  active;
};

/* =======================================================================
   VARIABEL GLOBAL UTAMA
   ======================================================================= */
int gameState   = GS_MENU;
int gFrameCount = 0;              /* penghitung frame global (untuk timing) */
int globalHitStop = 0;            /* freeze singkat saat pukulan mengenai   */
int slowMoTimer = 0;              /* frame tersisa dalam mode slow-mo       */
float timeScale = 1.0f;           /* dipakai untuk slow-mo (bukan physics dt asli, tapi step-skip) */

Player p1, p2;
bool   keys[256];
bool   keysPrev[256];             /* untuk deteksi baru-ditekan (edge)      */

Particle      particles[MAX_PARTICLES];
DamageNumber  dmgNumbers[MAX_DMGNUM];
AfterImage    afterImages[MAX_AFTERIMG];

/* kamera dinamis */
float camX = 0.0f, camY = 0.0f;
float camZoom = 1.0f, camZoomTarget = 1.0f;
int   camShakeTimer = 0;
float camShakeX = 0.0f, camShakeY = 0.0f;
float flashAlpha = 0.0f;

/* round & match */
int   roundPhase      = RP_READY;
int   roundPhaseTimer = 0;
int   currentRound    = 1;
int   matchTimer      = 99;
int   matchTimerTick  = 0;
int   winnerId        = 0;      /* 0 none, 1 P1, 2 P2 */

/* menu */
int   menuIndex = 0;
const int MENU_COUNT = 7;
const char *menuItems[7] = { "START GAME", "TRAINING", "VERSUS AI",
                              "DIFFICULTY", "SHOP", "CONTROLS", "CREDITS" };

int   pauseIndex = 0;
const int PAUSE_COUNT = 3;
const char *pauseItems[3] = { "RESUME", "RESTART", "QUIT TO MENU" };

int   diffIndex  = 2;  /* 1 easy, 2 normal, 3 hard */

bool  isTrainingMode  = false;
bool  trainInfHP      = true;
bool  trainInfEnergy  = true;
bool  trainHitboxOn   = false;
bool  trainAIOff      = false;

bool  showHitboxDebug = false;
float fpsDisplay = 60.0f;
int   fpsFrameAccum = 0;
int   fpsTimeAccum  = 0;

/* --- meta progression / akun --- */
long  accCoins        = 0;
int   accLevel        = 1;
long  accExp           = 0;
long  accExpToNext     = 500;
bool  accUnlocked[NUM_SKINS];
int   accSelectedSkin  = 0;

int   shopIndex = 0;

SkinDef skinDefs[NUM_SKINS] = {
    { "DEFAULT",      0.85f, 0.16f, 0.16f,  1.0f, 0.6f, 0.3f,     0 },
    { "CYBER WARRIOR",0.10f, 0.65f, 0.85f,  0.2f, 0.9f, 1.0f,  1500 },
    { "NINJA",        0.10f, 0.10f, 0.12f,  0.5f, 0.1f, 0.9f,  2000 },
    { "SHADOW",       0.05f, 0.05f, 0.08f,  0.6f, 0.05f, 0.8f, 5000 },
    { "NEON",         0.65f, 0.10f, 0.85f,  1.0f, 0.2f, 1.0f,  2500 },
    { "FLAME",        0.85f, 0.30f, 0.05f,  1.0f, 0.4f, 0.05f, 3000 },
    { "LEGEND",       0.85f, 0.70f, 0.10f,  1.0f, 0.9f, 0.3f, 10000 }
};

#define MAX_TOAST 5
Toast toasts[MAX_TOAST];

bool achFirstWin = false, achCombo10 = false, achPerfect = false,
     achComboMaster = false, achChampion = false;

/* =======================================================================
   PROTOTYPE FUNGSI
   ======================================================================= */
/* umum */
float clampf(float v, float lo, float hi);
float lerp(float a, float b, float t);
float easeOutQuad(float t);
float easeInOutQuad(float t);
void  drawText(float x, float y, const char *text, void *font);
float textWidth(const char *text, void *font);
void  drawRect(float cx, float cy, float w, float h);
void  drawRectAlpha(float cx, float cy, float w, float h, float a);
void  drawCircle(float cx, float cy, float r, int seg);
void  drawTriangle(float x1,float y1,float x2,float y2,float x3,float y3);
void  drawLineSeg(float x1,float y1,float x2,float y2,float width);

/* particle & fx */
void  spawnParticle(int type, float x, float y, int count);
void  spawnRing(float x, float y);
void  spawnSlash(float x, float y, float angle);
void  updateParticles();
void  drawParticles();
void  spawnDamageNumber(float x, float y, int value, bool crit);
void  updateDamageNumbers();
void  drawDamageNumbers();
void  spawnAfterImage(Player *p);
void  updateAfterImages();
void  drawAfterImages();
void  pushToast(const char *text);
void  updateToasts();
void  drawToasts();

/* player / animation */
void  initPlayer(Player *p, float startX, bool faceRight, const char *nm, int aiLvl);
void  applySkin(Player *p, int skinId);
void  beginBlend(Player *p);
AnimPose blendPose(const AnimPose &from, const AnimPose &to, float t);
void  computeTargetPose(Player *p, AnimPose *out);
void  updateAnimationPose(Player *p);
void  drawCharacter(Player *p);
void  drawShadow(Player *p);
void  pushInputEvent(Player *p, char code);
void  detectCombo(Player *p, char justPressed);
bool  matchMotion(Player *p, const char *pattern, int patLen);
void  detectSpecialMoves(Player *p, char justPressed);
void  handlePlayerInput();
void  physicsStep(Player *p);
void  attackSystem(Player *p, Player *opp);
void  startAttack(Player *p, int state, int duration, int cdField);
bool  canCancelAttack(Player *p);

/* AI */
void  enemyAI();

/* collision */
void  applyHit(Player *attacker, Player *defender, int dmg, bool isSpecial, bool isSuper);
void  collisionCheck();

/* camera */
void  updateCamera();

/* arena / background */
void  drawBackground();
void  drawArena();

/* HUD */
void  drawHealthBar(float x, float y, Player *p, bool flipRight);
void  drawEnergyBar(float x, float y, Player *p, bool flipRight);
void  drawHUD();
void  drawRoundBanner();

/* menu screens */
void  drawMainMenu();
void  drawDifficultyMenu();
void  drawControlsScreen();
void  drawCreditsScreen();
void  drawPauseMenu();
void  drawMatchOverScreen();
void  drawShopMenu();

/* game logic */
void  resetPlayerRound(Player *p, float startX, bool faceRight);
void  startNewMatch(bool training);
void  startNewRound();
void  updateRoundSystem();
void  checkMatchWinner();
void  awardMatchRewards(bool won, int comboMax, bool perfect);
void  checkAchievements(int comboMax, bool perfect);
void  addExp(long amount);

/* save / load */
void  saveGame();
void  loadGame();

/* audio placeholder */
void  PlayPunch();
void  PlayKick();
void  PlayJump();
void  PlaySpecial();
void  PlaySuper();
void  PlayBlock();
void  PlayWin();
void  PlayMenuSound();
void  PlayCoinSound();
void  PlayUnlockSound();
void  PlayComboSound();
void  PlayLoseSound();

/* glut callback */
void  init();
void  display();
void  reshape(int w, int h);
void  keyboard(unsigned char key, int x, int y);
void  keyboardUp(unsigned char key, int x, int y);
void  specialKeyDown(int key, int x, int y);
void  update(int value);

/* =======================================================================
   ====================   F U N G S I   U M U M   =========================
   ======================================================================= */
float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

float lerp(float a, float b, float t)
{
    return a + (b - a) * t;
}

/* easing dasar dipakai supaya transisi (landing, blend, dash) tidak linear
   kaku -- percepatan di awal / perlambatan di akhir */
float easeOutQuad(float t)
{
    t = clampf(t, 0.0f, 1.0f);
    return 1.0f - (1.0f - t) * (1.0f - t);
}

float easeInOutQuad(float t)
{
    t = clampf(t, 0.0f, 1.0f);
    if (t < 0.5f) return 2.0f * t * t;
    float k = -2.0f * t + 2.0f;
    return 1.0f - (k * k) / 2.0f;
}

float textWidth(const char *text, void *font)
{
    float w = 0.0f;
    float perChar = 9.0f;
    if (font == GLUT_BITMAP_TIMES_ROMAN_24) perChar = 12.0f;
    if (font == GLUT_BITMAP_HELVETICA_10)   perChar = 6.0f;
    w = (float)strlen(text) * perChar;
    return w;
}

void drawText(float x, float y, const char *text, void *font)
{
    int i;
    glRasterPos2f(x, y);
    for (i = 0; text[i] != '\0'; i++)
    {
        glutBitmapCharacter(font, text[i]);
    }
}

void drawRect(float cx, float cy, float w, float h)
{
    float col[4];
    glGetFloatv(GL_CURRENT_COLOR, col);

    glBegin(GL_QUADS);
        glVertex2f(cx - w / 2, cy - h / 2);
        glVertex2f(cx + w / 2, cy - h / 2);
        glVertex2f(cx + w / 2, cy + h / 2);
        glVertex2f(cx - w / 2, cy + h / 2);
    glEnd();

    glColor3f(0.04f, 0.04f, 0.04f);
    glLineWidth(1.6f);
    glBegin(GL_LINE_LOOP);
        glVertex2f(cx - w / 2, cy - h / 2);
        glVertex2f(cx + w / 2, cy - h / 2);
        glVertex2f(cx + w / 2, cy + h / 2);
        glVertex2f(cx - w / 2, cy + h / 2);
    glEnd();

    glColor4f(col[0], col[1], col[2], col[3]);
}

void drawRectAlpha(float cx, float cy, float w, float h, float a)
{
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    float col[4];
    glGetFloatv(GL_CURRENT_COLOR, col);
    glColor4f(col[0], col[1], col[2], a);
    glBegin(GL_QUADS);
        glVertex2f(cx - w / 2, cy - h / 2);
        glVertex2f(cx + w / 2, cy - h / 2);
        glVertex2f(cx + w / 2, cy + h / 2);
        glVertex2f(cx - w / 2, cy + h / 2);
    glEnd();
    glDisable(GL_BLEND);
    glColor4f(col[0], col[1], col[2], col[3]);
}

void drawCircle(float cx, float cy, float r, int seg)
{
    int i;
    float col[4];
    glGetFloatv(GL_CURRENT_COLOR, col);

    glBegin(GL_POLYGON);
    for (i = 0; i < seg; i++)
    {
        float t = 2.0f * PI * (float)i / (float)seg;
        glVertex2f(cx + r * (float)cos(t), cy + r * (float)sin(t));
    }
    glEnd();
    glColor4f(col[0], col[1], col[2], col[3]);
}

void drawTriangle(float x1,float y1,float x2,float y2,float x3,float y3)
{
    glBegin(GL_TRIANGLES);
        glVertex2f(x1, y1);
        glVertex2f(x2, y2);
        glVertex2f(x3, y3);
    glEnd();
}

void drawLineSeg(float x1,float y1,float x2,float y2,float width)
{
    glLineWidth(width);
    glBegin(GL_LINES);
        glVertex2f(x1, y1);
        glVertex2f(x2, y2);
    glEnd();
}

/* =======================================================================
   ===================   S I S T E M   P A R T I K E L   ===================
   (object pool: array tetap, elemen dipakai ulang lewat flag 'active')
   ======================================================================= */
void spawnParticle(int type, float x, float y, int count)
{
    int i, made = 0;
    for (i = 0; i < MAX_PARTICLES && made < count; i++)
    {
        if (particles[i].active) continue;

        Particle *pt = &particles[i];
        pt->active = true;
        pt->type = type;
        pt->x = x; pt->y = y;
        pt->life = 1.0f;
        pt->angle = 0.0f;

        switch (type)
        {
        case PT_SPARK:
            pt->vx = ((float)(rand() % 200) / 100.0f - 1.0f) * 4.0f;
            pt->vy = ((float)(rand() % 200) / 100.0f) * 4.0f;
            pt->size = 3.0f + (float)(rand() % 3);
            pt->rr = 1.0f; pt->gg = 0.9f; pt->bb = 0.3f;
            break;
        case PT_DUST:
            pt->vx = ((float)(rand() % 100) / 100.0f - 0.5f) * 3.0f;
            pt->vy = ((float)(rand() % 100) / 100.0f) * 2.0f;
            pt->size = 5.0f + (float)(rand() % 4);
            pt->rr = 0.75f; pt->gg = 0.72f; pt->bb = 0.65f;
            break;
        case PT_FIRE:
            pt->vx = ((float)(rand() % 100) / 100.0f - 0.5f) * 2.0f;
            pt->vy = ((float)(rand() % 100) / 100.0f) * 3.0f + 1.0f;
            pt->size = 6.0f + (float)(rand() % 5);
            pt->rr = 1.0f; pt->gg = 0.5f; pt->bb = 0.05f;
            break;
        case PT_EXPLOSION:
            pt->vx = ((float)(rand() % 300) / 100.0f - 1.5f) * 5.0f;
            pt->vy = ((float)(rand() % 300) / 100.0f - 1.0f) * 5.0f;
            pt->size = 8.0f + (float)(rand() % 8);
            pt->rr = 1.0f; pt->gg = 0.8f; pt->bb = 0.2f;
            break;
        case PT_BLOCKSPARK:
            pt->vx = ((float)(rand() % 200) / 100.0f - 1.0f) * 3.0f;
            pt->vy = ((float)(rand() % 150) / 100.0f);
            pt->size = 3.0f;
            pt->rr = 0.5f; pt->gg = 0.8f; pt->bb = 1.0f;
            break;
        case PT_RING:
            pt->vx = 0.0f; pt->vy = 0.0f;
            pt->size = 6.0f;
            pt->rr = 1.0f; pt->gg = 0.95f; pt->bb = 0.7f;
            break;
        case PT_SLASH:
            pt->vx = 0.0f; pt->vy = 0.0f;
            pt->size = 46.0f;
            pt->rr = 1.0f; pt->gg = 1.0f; pt->bb = 1.0f;
            break;
        case PT_AURA:
            pt->vx = ((float)(rand()%100)/100.0f - 0.5f) * 0.6f;
            pt->vy = 0.6f + (float)(rand()%100)/100.0f * 0.8f;
            pt->size = 3.0f + (float)(rand()%3);
            pt->rr = 1.0f; pt->gg = 0.9f; pt->bb = 0.4f;
            break;
        default: /* PT_GLOW */
            pt->vx = 0.0f; pt->vy = 0.3f;
            pt->size = 20.0f;
            pt->rr = 1.0f; pt->gg = 1.0f; pt->bb = 0.6f;
            break;
        }
        made++;
    }
}

void spawnRing(float x, float y)
{
    spawnParticle(PT_RING, x, y, 1);
}

void spawnSlash(float x, float y, float angle)
{
    int i;
    for (i = 0; i < MAX_PARTICLES; i++)
    {
        if (particles[i].active) continue;
        spawnParticle(PT_SLASH, x, y, 1);
        particles[i].angle = angle;
        return;
    }
}

void updateParticles()
{
    int i;
    for (i = 0; i < MAX_PARTICLES; i++)
    {
        if (!particles[i].active) continue;
        Particle *pt = &particles[i];
        pt->x += pt->vx;
        pt->y += pt->vy;
        if (pt->type == PT_FIRE) pt->vy += 0.05f;       /* naik lalu melambat */
        else if (pt->type != PT_RING && pt->type != PT_SLASH) pt->vy -= 0.15f; /* gravitasi partikel */

        if (pt->type == PT_RING)  { pt->size += 3.2f; pt->life -= 0.07f; }
        else if (pt->type == PT_SLASH) { pt->life -= 0.14f; }
        else if (pt->type == PT_AURA) { pt->life -= 0.02f; }
        else pt->life -= (pt->type == PT_EXPLOSION) ? 0.035f : 0.045f;

        if (pt->life <= 0.0f) pt->active = false;
    }
}

void drawParticles()
{
    int i;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (i = 0; i < MAX_PARTICLES; i++)
    {
        if (!particles[i].active) continue;
        Particle *pt = &particles[i];
        glColor4f(pt->rr, pt->gg, pt->bb, clampf(pt->life, 0.0f, 1.0f));

        if (pt->type == PT_SPARK || pt->type == PT_BLOCKSPARK)
        {
            glPointSize(pt->size);
            glBegin(GL_POINTS);
                glVertex2f(pt->x, pt->y);
            glEnd();
        }
        else if (pt->type == PT_RING)
        {
            glLineWidth(3.0f);
            int s;
            glBegin(GL_LINE_LOOP);
            for (s = 0; s < 24; s++)
            {
                float t = 2.0f * PI * (float)s / 24.0f;
                glVertex2f(pt->x + pt->size * (float)cos(t) * 1.6f, pt->y + pt->size * (float)sin(t));
            }
            glEnd();
        }
        else if (pt->type == PT_SLASH)
        {
            glPushMatrix();
                glTranslatef(pt->x, pt->y, 0.0f);
                glRotatef(pt->angle, 0.0f, 0.0f, 1.0f);
                drawRect(0.0f, 0.0f, pt->size * pt->life + 6.0f, 5.0f);
            glPopMatrix();
        }
        else
        {
            drawCircle(pt->x, pt->y, pt->size * pt->life + 1.0f, 10);
        }
    }
    glDisable(GL_BLEND);
}

void spawnDamageNumber(float x, float y, int value, bool crit)
{
    int i;
    for (i = 0; i < MAX_DMGNUM; i++)
    {
        if (dmgNumbers[i].active) continue;
        dmgNumbers[i].active = true;
        dmgNumbers[i].x = x;
        dmgNumbers[i].y = y;
        dmgNumbers[i].vy = 2.2f;
        dmgNumbers[i].life = 1.0f;
        dmgNumbers[i].value = value;
        dmgNumbers[i].isCritical = crit;
        return;
    }
}

void updateDamageNumbers()
{
    int i;
    for (i = 0; i < MAX_DMGNUM; i++)
    {
        if (!dmgNumbers[i].active) continue;
        dmgNumbers[i].y += dmgNumbers[i].vy;
        dmgNumbers[i].vy -= 0.06f;
        dmgNumbers[i].life -= 0.018f;
        if (dmgNumbers[i].life <= 0.0f) dmgNumbers[i].active = false;
    }
}

void drawDamageNumbers()
{
    int i;
    char buf[8];
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (i = 0; i < MAX_DMGNUM; i++)
    {
        if (!dmgNumbers[i].active) continue;
        sprintf(buf, "%d", dmgNumbers[i].value);
        if (dmgNumbers[i].isCritical) glColor4f(1.0f, 0.25f, 0.15f, dmgNumbers[i].life);
        else                          glColor4f(1.0f, 0.95f, 0.3f, dmgNumbers[i].life);
        drawText(dmgNumbers[i].x, dmgNumbers[i].y, buf,
                  dmgNumbers[i].isCritical ? GLUT_BITMAP_TIMES_ROMAN_24 : GLUT_BITMAP_HELVETICA_18);
    }
    glDisable(GL_BLEND);
}

void spawnAfterImage(Player *p)
{
    int i;
    for (i = 0; i < MAX_AFTERIMG; i++)
    {
        if (afterImages[i].active) continue;
        afterImages[i].active = true;
        afterImages[i].x = p->x;
        afterImages[i].y = p->y;
        afterImages[i].facing = p->facing;
        afterImages[i].r = p->r; afterImages[i].g = p->g; afterImages[i].b = p->b;
        afterImages[i].alpha = 0.45f;
        return;
    }
}

void updateAfterImages()
{
    int i;
    for (i = 0; i < MAX_AFTERIMG; i++)
    {
        if (!afterImages[i].active) continue;
        afterImages[i].alpha -= 0.045f;
        if (afterImages[i].alpha <= 0.0f) afterImages[i].active = false;
    }
}

void drawAfterImages()
{
    int i;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (i = 0; i < MAX_AFTERIMG; i++)
    {
        if (!afterImages[i].active) continue;
        glPushMatrix();
            glTranslatef(afterImages[i].x, afterImages[i].y, 0.0f);
            glScalef((float)afterImages[i].facing, 1.0f, 1.0f);
            glColor4f(afterImages[i].r, afterImages[i].g, afterImages[i].b, afterImages[i].alpha);
            drawRect(0.0f, 70.0f, 32.0f, 60.0f);
            drawCircle(0.0f, 110.0f, 15.0f, 14);
        glPopMatrix();
    }
    glDisable(GL_BLEND);
}

/* --- toast kecil (reward / achievement popup) --- */
void pushToast(const char *text)
{
    int i;
    for (i = 0; i < MAX_TOAST; i++)
    {
        if (toasts[i].active) continue;
        toasts[i].active = true;
        toasts[i].life = 150;
        strncpy(toasts[i].text, text, 47);
        toasts[i].text[47] = '\0';
        return;
    }
}

void updateToasts()
{
    int i;
    for (i = 0; i < MAX_TOAST; i++)
    {
        if (!toasts[i].active) continue;
        toasts[i].life--;
        if (toasts[i].life <= 0) toasts[i].active = false;
    }
}

void drawToasts()
{
    int i, row = 0;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (i = 0; i < MAX_TOAST; i++)
    {
        if (!toasts[i].active) continue;
        float a = clampf((float)toasts[i].life / 40.0f, 0.0f, 1.0f);
        float yy = WIN_H - 200.0f - row * 34.0f;
        glColor4f(0.0f, 0.0f, 0.0f, 0.55f * a);
        drawRect(WIN_W/2.0f, yy, textWidth(toasts[i].text, GLUT_BITMAP_HELVETICA_18) + 30.0f, 26.0f);
        glColor4f(1.0f, 0.9f, 0.3f, a);
        drawText(WIN_W/2.0f - textWidth(toasts[i].text, GLUT_BITMAP_HELVETICA_18)/2.0f, yy - 6.0f,
                  toasts[i].text, GLUT_BITMAP_HELVETICA_18);
        row++;
    }
    glDisable(GL_BLEND);
}

/* =======================================================================
   =========================   P L A Y E R   ==============================
   ======================================================================= */
void applySkin(Player *p, int skinId)
{
    if (skinId < 0 || skinId >= NUM_SKINS) skinId = 0;
    p->skinId = skinId;
    /* P2/AI tetap dapat variasi warna tim biru bila memakai skin default,
       supaya kedua pemain masih mudah dibedakan */
    p->r = skinDefs[skinId].r;
    p->g = skinDefs[skinId].g;
    p->b = skinDefs[skinId].b;
}

void initPlayer(Player *p, float startX, bool faceRight, const char *nm, int aiLvl)
{
    memset(p, 0, sizeof(Player));
    p->x = startX;
    p->y = GROUND_Y;
    p->width = PLAYER_W;
    p->height = PLAYER_H;
    p->facing = faceRight ? 1 : -1;
    p->health = MAX_HEALTH;
    p->displayHealth = (float)MAX_HEALTH;
    p->energy = 0;
    p->displayEnergy = 0.0f;
    p->state = ST_IDLE;
    p->aiLevel = aiLvl;
    p->tookNoDamage = true;
    p->blendDuration = 1;
    p->blendTimer = 0;
    strncpy(p->name, nm, 15);
    if (faceRight) applySkin(p, accSelectedSkin);
    else           { p->r = 0.15f; p->g = 0.35f; p->b = 0.9f; p->skinId = 0; }
}

/* mulai blending: simpan pose saat ini sbg titik awal interpolasi supaya
   pindah state (mis. idle -> punch) tidak melompat kaku */
void beginBlend(Player *p)
{
    p->blendFrom = p->pose;
    p->blendTimer = POSE_BLEND_FRAMES;
    p->blendDuration = POSE_BLEND_FRAMES;
}

AnimPose blendPose(const AnimPose &from, const AnimPose &to, float t)
{
    AnimPose r;
    float e = easeInOutQuad(t);
    r.headTilt   = lerp(from.headTilt, to.headTilt, e);
    r.bodyLean   = lerp(from.bodyLean, to.bodyLean, e);
    r.bodyBob    = lerp(from.bodyBob, to.bodyBob, e);
    r.bodyTwist  = lerp(from.bodyTwist, to.bodyTwist, e);
    r.hairSway   = lerp(from.hairSway, to.hairSway, e);
    r.armUpperL  = lerp(from.armUpperL, to.armUpperL, e);
    r.armLowerL  = lerp(from.armLowerL, to.armLowerL, e);
    r.armUpperR  = lerp(from.armUpperR, to.armUpperR, e);
    r.armLowerR  = lerp(from.armLowerR, to.armLowerR, e);
    r.handGripL  = lerp(from.handGripL, to.handGripL, e);
    r.handGripR  = lerp(from.handGripR, to.handGripR, e);
    r.legUpperL  = lerp(from.legUpperL, to.legUpperL, e);
    r.legLowerL  = lerp(from.legLowerL, to.legLowerL, e);
    r.legUpperR  = lerp(from.legUpperR, to.legUpperR, e);
    r.legLowerR  = lerp(from.legLowerR, to.legLowerR, e);
    r.footTiltL  = lerp(from.footTiltL, to.footTiltL, e);
    r.footTiltR  = lerp(from.footTiltR, to.footTiltR, e);
    r.squash     = lerp(from.squash, to.squash, e);
    return r;
}

/* ---- ANIMASI: hitung POSE TARGET berdasarkan state (tanpa blending) ----
   Fungsi lama "updateAnimationPose" dipecah: bagian ini murni menghitung
   target, lalu updateAnimationPose() yang menerapkan blending di atasnya. */
void computeTargetPose(Player *p, AnimPose *out)
{
    AnimPose ps;
    float t = (float)p->frame;

    /* nilai default (pose netral berdiri) -- nafas halus */
    ps.headTilt = (float)sin(t * 0.05f) * 2.0f;
    ps.bodyLean = 0.0f;
    ps.bodyTwist = 0.0f;
    ps.bodyBob  = (float)sin(t * 0.08f) * 2.5f;
    ps.hairSway = (float)sin(t * 0.06f + 1.0f) * 5.0f;
    ps.armUpperL = -6.0f; ps.armLowerL = 8.0f;
    ps.armUpperR = 6.0f;  ps.armLowerR = -8.0f;
    ps.handGripL = 0.2f; ps.handGripR = 0.2f;
    ps.legUpperL = -4.0f; ps.legLowerL = 4.0f;
    ps.legUpperR = 4.0f;  ps.legLowerR = -4.0f;
    ps.footTiltL = 0.0f;  ps.footTiltR = 0.0f;
    ps.squash = 1.0f;

    switch (p->state)
    {
    case ST_IDLE:
        ps.bodyBob  = (float)sin(t * 0.07f) * 3.0f;
        ps.headTilt = (float)sin(t * 0.045f) * 3.0f;
        ps.armUpperL = -8.0f + (float)sin(t * 0.07f) * 3.0f;
        ps.armUpperR =  8.0f + (float)sin(t * 0.07f + 1.5f) * 3.0f;
        ps.hairSway = (float)sin(t * 0.05f) * 6.0f;
        break;

    case ST_WALK:
        ps.legUpperL = (float)sin(t * 0.32f) * 28.0f;
        ps.legUpperR = (float)sin(t * 0.32f + PI) * 28.0f;
        ps.legLowerL = (float)fabs(sin(t * 0.32f)) * 18.0f;
        ps.legLowerR = (float)fabs(sin(t * 0.32f + PI)) * 18.0f;
        ps.armUpperL = (float)sin(t * 0.32f + PI) * 20.0f;
        ps.armUpperR = (float)sin(t * 0.32f) * 20.0f;
        ps.bodyBob = (float)fabs(sin(t * 0.32f)) * 3.5f;
        ps.bodyLean = 3.0f;
        break;

    case ST_RUN:
        ps.legUpperL = (float)sin(t * 0.5f) * 42.0f;
        ps.legUpperR = (float)sin(t * 0.5f + PI) * 42.0f;
        ps.legLowerL = (float)fabs(sin(t * 0.5f)) * 30.0f;
        ps.legLowerR = (float)fabs(sin(t * 0.5f + PI)) * 30.0f;
        ps.armUpperL = (float)sin(t * 0.5f + PI) * 32.0f;
        ps.armUpperR = (float)sin(t * 0.5f) * 32.0f;
        ps.bodyLean = 14.0f;
        ps.bodyBob = (float)fabs(sin(t * 0.5f)) * 4.0f;
        break;

    case ST_JUMP:
    {
        /* squash sesaat sebelum naik (frame awal), lalu stretch saat naik */
        float k = clampf(t / 10.0f, 0.0f, 1.0f);
        ps.squash = lerp(0.82f, 1.15f, easeOutQuad(k));
        ps.legUpperL = -22.0f; ps.legUpperR = -14.0f;
        ps.legLowerL = 30.0f;  ps.legLowerR = 22.0f;
        ps.armUpperL = -30.0f; ps.armUpperR = -20.0f;
        ps.bodyLean = -6.0f;
        break;
    }
    case ST_FALL:
        ps.legUpperL = 10.0f; ps.legUpperR = 16.0f;
        ps.legLowerL = -14.0f; ps.legLowerR = -10.0f;
        ps.armUpperL = 18.0f; ps.armUpperR = 12.0f;
        ps.bodyLean = 6.0f;
        ps.squash = p->fastFalling ? 1.2f : 1.05f;
        break;

    case ST_LAND:
    {
        float k = 1.0f - easeOutQuad((float)p->frame / (float)DUR_LAND);
        ps.squash = 1.0f - 0.28f * k;
        ps.legUpperL = -18.0f; ps.legUpperR = -18.0f;
        ps.legLowerL = 26.0f;  ps.legLowerR = 26.0f;
        ps.bodyBob = -8.0f * k;
        break;
    }
    case ST_CROUCH:
        ps.bodyBob = -22.0f;
        ps.legUpperL = -20.0f; ps.legUpperR = 20.0f;
        ps.legLowerL = 34.0f;  ps.legLowerR = 34.0f;
        ps.headTilt = -4.0f;
        break;

    case ST_BLOCK:
        ps.armUpperL = -34.0f; ps.armLowerL = 40.0f;
        ps.armUpperR = 30.0f;  ps.armLowerR = -10.0f;
        ps.bodyLean = -8.0f;
        ps.headTilt = -6.0f;
        break;

    case ST_PUNCH_LIGHT:
    {
        float k = 1.0f - (float)p->attackTimer / (float)DUR_PLIGHT;
        float ek = easeOutQuad(k);
        ps.armUpperR = 20.0f + ek * 55.0f;
        ps.armLowerR = -8.0f + ek * 20.0f;
        ps.bodyLean = ek * 10.0f;
        ps.bodyTwist = ek * 14.0f;
        ps.handGripR = 1.0f;
        break;
    }
    case ST_PUNCH_HEAVY:
    {
        float k = 1.0f - (float)p->attackTimer / (float)DUR_PHEAVY;
        float ek = easeOutQuad(k);
        ps.armUpperL = -18.0f - ek * 10.0f;
        ps.armUpperR = 30.0f + ek * 70.0f;
        ps.armLowerR = -10.0f + ek * 26.0f;
        ps.bodyLean = ek * 18.0f;
        ps.bodyTwist = ek * 26.0f;
        ps.bodyBob = (float)sin(k * PI) * 4.0f;
        ps.handGripR = 1.0f;
        break;
    }
    case ST_KICK_LIGHT:
    {
        float k = 1.0f - (float)p->attackTimer / (float)DUR_KLIGHT;
        float ek = easeOutQuad(k);
        ps.legUpperR = 10.0f + ek * 60.0f;
        ps.legLowerR = -6.0f + ek * 30.0f;
        ps.bodyLean = -ek * 8.0f;
        ps.armUpperL = -14.0f - ek * 10.0f;
        ps.armUpperR = 14.0f + ek * 10.0f;
        break;
    }
    case ST_KICK_HEAVY:
    {
        float k = 1.0f - (float)p->attackTimer / (float)DUR_KHEAVY;
        float ek = easeOutQuad(k);
        ps.legUpperR = 10.0f + ek * 85.0f;
        ps.legLowerR = -10.0f + ek * 40.0f;
        ps.bodyLean = -ek * 16.0f - (float)sin(k*PI)*6.0f;
        ps.bodyTwist = -ek * 20.0f;
        ps.armUpperL = -20.0f - ek * 20.0f;
        break;
    }
    case ST_AIR_ATTACK:
    {
        float k = 1.0f - (float)p->attackTimer / (float)DUR_AIR;
        ps.legUpperR = 20.0f + k * 40.0f;
        ps.armUpperR = 20.0f + k * 50.0f;
        ps.bodyLean = k * 10.0f;
        break;
    }
    case ST_HIT:
        ps.bodyLean = -16.0f;
        ps.headTilt = -14.0f;
        ps.armUpperL = -40.0f; ps.armUpperR = 34.0f;
        ps.squash = 0.92f;
        break;

    case ST_GUARD_HIT:
        ps.bodyLean = -10.0f;
        ps.armUpperL = -34.0f; ps.armLowerL = 40.0f;
        break;

    case ST_DASH:
        ps.bodyLean = 22.0f;
        ps.legUpperL = 30.0f; ps.legUpperR = -30.0f;
        ps.squash = 1.1f;
        break;

    case ST_BACK_DASH:
        ps.bodyLean = -22.0f;
        ps.legUpperL = -30.0f; ps.legUpperR = 30.0f;
        break;

    case ST_AIR_DASH:
        ps.bodyLean = 26.0f;
        ps.armUpperL = -26.0f; ps.armUpperR = -34.0f;
        ps.legUpperL = 18.0f; ps.legUpperR = 10.0f;
        break;

    case ST_SPECIAL:
    {
        float k = 1.0f - (float)p->attackTimer / (float)DUR_SPECIAL;
        ps.armUpperR = 10.0f + k * 60.0f;
        ps.bodyLean = 10.0f + k * 8.0f;
        ps.bodyTwist = k * 16.0f;
        break;
    }
    case ST_SUPER:
    {
        ps.bodyBob = (float)sin(t * 0.6f) * 6.0f;
        ps.armUpperL = -60.0f; ps.armUpperR = 60.0f;
        ps.headTilt = (float)sin(t*0.4f) * 6.0f;
        break;
    }
    case ST_WIN:
        ps.bodyBob = (float)fabs(sin(t * 0.1f)) * 8.0f;
        ps.armUpperL = -120.0f;
        ps.headTilt = 6.0f;
        break;

    case ST_LOSE:
    case ST_KO:
        ps.bodyLean = -70.0f;
        ps.headTilt = -20.0f;
        break;
    }

    *out = ps;
}

/* menerapkan blending: pose ditampilkan = interpolasi(blendFrom, target) */
void updateAnimationPose(Player *p)
{
    AnimPose target;
    computeTargetPose(p, &target);

    if (p->blendTimer > 0)
    {
        float t = 1.0f - ((float)p->blendTimer / (float)p->blendDuration);
        p->pose = blendPose(p->blendFrom, target, t);
        p->blendTimer--;
    }
    else
    {
        p->pose = target;
    }
}

void drawShadow(Player *p)
{
    float scale = 1.0f - clampf((p->y - GROUND_Y) / 260.0f, 0.0f, 0.65f);
    glPushMatrix();
        glTranslatef(p->x, GROUND_Y + 2.0f, 0.0f);
        glScalef(1.0f, 0.32f, 1.0f);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(0.0f, 0.0f, 0.0f, 0.4f);
        drawCircle(0.0f, 0.0f, 28.0f * scale, 20);
        glDisable(GL_BLEND);
    glPopMatrix();
}

/* menggambar karakter dengan rantai pivot (kepala-leher-badan-hip-
   upper/lower arm-upper/lower leg-foot) => "IK sederhana" via FK chain.
   Ditambah: jari sederhana, sarung tangan, sepatu, ikat pinggang,
   pelindung lutut, rambut multi-helai, dan aura saat energy penuh. */
void drawCharacter(Player *p)
{
    AnimPose *ps = &p->pose;
    float r = p->r, g = p->g, b = p->b;
    float faceDir = (float)p->facing;
    SkinDef *sk = &skinDefs[p->skinId];

    if (p->state == ST_KO && p->frame > DUR_KO) return;

    /* --- aura energy penuh: partikel mengambang tipis, digambar sebelum
       badan supaya terlihat seperti glow di belakang --- */
    if (p->energy >= MAX_ENERGY && p->state != ST_KO)
    {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(sk->auraR, sk->auraG, sk->auraB, 0.18f + 0.06f * (float)sin(gFrameCount*0.2f));
        drawCircle(p->x, p->y + 70.0f, 46.0f + (float)sin(gFrameCount*0.15f)*4.0f, 20);
        glDisable(GL_BLEND);
        if (gFrameCount % 6 == 0) spawnParticle(PT_AURA, p->x + (float)(rand()%40-20), p->y + 10.0f, 1);
    }

    glPushMatrix();
        glTranslatef(p->x, p->y, 0.0f);
        glScalef(faceDir * ps->squash, 1.0f / ((ps->squash - 1.0f) * 0.5f + 1.0f), 1.0f);

        if (p->state == ST_KO)
        {
            float fall = clampf((float)p->frame / 20.0f, 0.0f, 1.0f);
            glRotatef(80.0f * fall, 0.0f, 0.0f, 1.0f);
            glTranslatef(0.0f, -18.0f * fall, 0.0f);
        }

        glTranslatef(0.0f, ps->bodyBob, 0.0f);
        glRotatef(ps->bodyLean, 0.0f, 0.0f, 1.0f);

        /* ---- KAKI KIRI (upper->lower->foot->sepatu, pivot berantai) ---- */
        glPushMatrix();
            glTranslatef(-9.0f, 34.0f, 0.0f);
            glRotatef(ps->legUpperL, 0.0f, 0.0f, 1.0f);
            glColor3f(r * 0.45f, g * 0.45f, b * 0.45f);
            drawRect(0.0f, -18.0f, 15.0f, 38.0f);
            /* pelindung lutut */
            glColor3f(0.12f, 0.12f, 0.12f);
            drawCircle(0.0f, -34.0f, 6.5f, 10);
            glTranslatef(0.0f, -36.0f, 0.0f);
            glRotatef(-ps->legLowerL * 0.5f, 0.0f, 0.0f, 1.0f);
            glColor3f(r * 0.35f, g * 0.35f, b * 0.35f);
            drawRect(0.0f, -14.0f, 13.0f, 30.0f);
            glTranslatef(0.0f, -28.0f, 0.0f);
            /* sepatu */
            glColor3f(0.06f, 0.06f, 0.06f);
            drawRect(4.0f, -4.0f, 22.0f, 10.0f);
            glColor3f(sk->auraR*0.6f, sk->auraG*0.6f, sk->auraB*0.6f);
            drawRect(4.0f, -7.0f, 20.0f, 3.0f);
        glPopMatrix();

        /* ---- KAKI KANAN ---- */
        glPushMatrix();
            glTranslatef(9.0f, 34.0f, 0.0f);
            glRotatef(ps->legUpperR, 0.0f, 0.0f, 1.0f);
            glColor3f(r * 0.5f, g * 0.5f, b * 0.5f);
            drawRect(0.0f, -18.0f, 15.0f, 38.0f);
            glColor3f(0.12f, 0.12f, 0.12f);
            drawCircle(0.0f, -34.0f, 6.5f, 10);
            glTranslatef(0.0f, -36.0f, 0.0f);
            glRotatef(-ps->legLowerR * 0.5f, 0.0f, 0.0f, 1.0f);
            glColor3f(r * 0.4f, g * 0.4f, b * 0.4f);
            drawRect(0.0f, -14.0f, 13.0f, 30.0f);
            glTranslatef(0.0f, -28.0f, 0.0f);
            glColor3f(0.06f, 0.06f, 0.06f);
            drawRect(4.0f, -4.0f, 22.0f, 10.0f);
            glColor3f(sk->auraR*0.6f, sk->auraG*0.6f, sk->auraB*0.6f);
            drawRect(4.0f, -7.0f, 20.0f, 3.0f);
        glPopMatrix();

        /* ---- BADAN (hip -> torso) ---- */
        glPushMatrix();
            glRotatef(ps->bodyTwist, 0.0f, 0.0f, 1.0f);
            glColor3f(r, g, b);
            drawRect(0.0f, 76.0f, 36.0f, 58.0f);

            glColor3f(clampf(r*1.3f,0,1), clampf(g*1.3f,0,1), clampf(b*1.3f,0,1));
            drawTriangle(-11.0f, 99.0f, 11.0f, 99.0f, 0.0f, 84.0f);

            /* ikat pinggang */
            glColor3f(0.08f,0.08f,0.08f);
            drawRect(0.0f, 52.0f, 38.0f, 8.0f);
            glColor3f(sk->auraR, sk->auraG, sk->auraB);
            drawRect(0.0f, 52.0f, 8.0f, 8.0f);

            /* ---- TANGAN KIRI (upper->lower->sarung tangan->jari) ---- */
            glPushMatrix();
                glTranslatef(-17.0f, 96.0f, 0.0f);
                glRotatef(ps->armUpperL, 0.0f, 0.0f, 1.0f);
                glColor3f(r * 0.75f, g * 0.75f, b * 0.75f);
                drawRect(0.0f, -14.0f, 13.0f, 32.0f);
                glTranslatef(0.0f, -30.0f, 0.0f);
                glRotatef(ps->armLowerL, 0.0f, 0.0f, 1.0f);
                glColor3f(1.0f, 0.85f, 0.7f);
                drawRect(0.0f, -12.0f, 11.0f, 26.0f);
                glTranslatef(0.0f, -24.0f, 0.0f);
                /* sarung tangan */
                glColor3f(r * 0.55f, g * 0.55f, b * 0.55f);
                drawCircle(0.0f, -6.0f, 9.0f, 10);
                /* jari sederhana: 2 kotak kecil mewakili genggaman */
                glColor3f(r*0.4f, g*0.4f, b*0.4f);
                drawRect(-3.0f, -13.0f - ps->handGripL*3.0f, 4.0f, 6.0f);
                drawRect(3.0f, -13.0f - ps->handGripL*3.0f, 4.0f, 6.0f);
            glPopMatrix();

            /* ---- TANGAN KANAN (tangan penyerang utama) ---- */
            glPushMatrix();
                glTranslatef(17.0f, 96.0f, 0.0f);
                glRotatef(-ps->armUpperR, 0.0f, 0.0f, 1.0f);
                glColor3f(r * 0.8f, g * 0.8f, b * 0.8f);
                drawRect(0.0f, -14.0f, 13.0f, 32.0f);
                glTranslatef(0.0f, -30.0f, 0.0f);
                glRotatef(-ps->armLowerR, 0.0f, 0.0f, 1.0f);
                glColor3f(1.0f, 0.85f, 0.7f);
                drawRect(0.0f, -12.0f, 11.0f, 26.0f);
                glTranslatef(0.0f, -24.0f, 0.0f);
                glColor3f(r * 0.6f, g * 0.6f, b * 0.6f);
                drawCircle(0.0f, -6.0f, 9.0f, 10);
                glColor3f(r*0.42f, g*0.42f, b*0.42f);
                drawRect(-3.0f, -13.0f - ps->handGripR*3.0f, 4.0f, 6.0f);
                drawRect(3.0f, -13.0f - ps->handGripR*3.0f, 4.0f, 6.0f);
            glPopMatrix();

            /* ---- LEHER & KEPALA ---- */
            glPushMatrix();
                glTranslatef(0.0f, 108.0f, 0.0f);
                glRotatef(ps->headTilt, 0.0f, 0.0f, 1.0f);

                glColor3f(1.0f, 0.85f, 0.7f);
                drawRect(0.0f, 4.0f, 10.0f, 10.0f); /* leher */
                drawCircle(0.0f, 18.0f, 17.0f, 20);

                /* rambut: beberapa helai spike bergaya anime, bergoyang halus */
                glColor3f(clampf(r*0.35f,0,1), clampf(g*0.35f,0,1), clampf(b*0.35f+0.15f,0,1));
                drawTriangle(-15.0f + ps->hairSway*0.2f, 24.0f, -2.0f + ps->hairSway, 48.0f, 5.0f, 26.0f);
                drawTriangle(3.0f, 27.0f, 13.0f + ps->hairSway, 50.0f, 17.0f, 24.0f);
                drawTriangle(-4.0f, 29.0f, 6.0f + ps->hairSway*0.6f, 56.0f, 11.0f, 28.0f);
                drawTriangle(-10.0f, 22.0f, -16.0f + ps->hairSway*0.4f, 40.0f, -2.0f, 24.0f);
                drawTriangle(8.0f, 23.0f, 18.0f + ps->hairSway*0.3f, 38.0f, 3.0f, 25.0f);

                glColor3f(0.05f, 0.05f, 0.05f);
                drawCircle(7.0f, 18.0f, 2.2f, 8);
            glPopMatrix();
        glPopMatrix();

    glPopMatrix();
}

/* ---- rekam tombol ke buffer input (dipakai combo & special-move) ---- */
void pushInputEvent(Player *p, char code)
{
    if (p->inputBufCount >= MAX_INPUTBUF)
    {
        int i;
        for (i = 1; i < MAX_INPUTBUF; i++) p->inputBuf[i-1] = p->inputBuf[i];
        p->inputBufCount = MAX_INPUTBUF - 1;
    }
    p->inputBuf[p->inputBufCount].code = code;
    p->inputBuf[p->inputBufCount].frame = gFrameCount;
    p->inputBufCount++;
}

/* cek apakah 'patLen' event terakhir cocok dengan 'pattern' dan semuanya
   terjadi dalam jendela waktu MOTION_WINDOW (deteksi motion disederhanakan
   karena tombol digital, bukan analog stick) */
bool matchMotion(Player *p, const char *pattern, int patLen)
{
    int n = p->inputBufCount;
    if (n < patLen) return false;
    int i;
    for (i = 0; i < patLen; i++)
    {
        if (p->inputBuf[n - patLen + i].code != pattern[i]) return false;
    }
    int span = p->inputBuf[n-1].frame - p->inputBuf[n-patLen].frame;
    return span <= MOTION_WINDOW;
}

/* combo ringan: J, JJ, JJJ, JK, JJKK -- reset jika telat */
void detectCombo(Player *p, char justPressed)
{
    if (justPressed != 'J' && justPressed != 'K') return;

    if (p->comboTimer <= 0)
    {
        p->comboStep = 0;
    }

    if (justPressed == 'J')
    {
        if (p->comboStep == 0 || p->comboStep == 2) p->comboStep++;
        else p->comboStep = 1;
    }
    else /* 'K' */
    {
        if (p->comboStep == 1 || p->comboStep == 3) p->comboStep++;
        else p->comboStep = 0;
    }
    p->comboTimer = COMBO_WINDOW;
}

void detectSpecialMoves(Player *p, char justPressed)
{
    if (justPressed != 'J' && justPressed != 'K') return;

    /* Fireball: down, forward, punch  ( S, D, J ) */
    char fireballPat[3] = { 'S', 'D', 'J' };
    /* Uppercut: down, back, kick      ( S, A, K ) */
    char uppercutPat[3] = { 'S', 'A', 'K' };
    /* Dash Punch: back, back, forward, punch ( A, A, D, J ) */
    char dashPunchPat[4] = { 'A', 'A', 'D', 'J' };

    if (justPressed == 'J' && p->cdFireball <= 0 && matchMotion(p, fireballPat, 3))
    {
        startAttack(p, ST_SPECIAL, DUR_SPECIAL, 0);
        p->cdFireball = 75;
        spawnParticle(PT_FIRE, p->x + p->facing * 40.0f, p->y + 70.0f, 10);
        spawnSlash(p->x + p->facing * 30.0f, p->y + 75.0f, p->facing > 0 ? 0.0f : 180.0f);
        PlaySpecial();
    }
    else if (justPressed == 'K' && p->cdUppercut <= 0 && matchMotion(p, uppercutPat, 3))
    {
        startAttack(p, ST_SPECIAL, DUR_SPECIAL, 0);
        p->cdUppercut = 90;
        p->vy = JUMP_FORCE * 0.9f;
        p->isAirborne = true;
        spawnSlash(p->x + p->facing * 20.0f, p->y + 60.0f, 90.0f);
        PlaySpecial();
    }
    else if (justPressed == 'J' && p->cdDashPunch <= 0 && matchMotion(p, dashPunchPat, 4))
    {
        startAttack(p, ST_SPECIAL, DUR_SPECIAL, 0);
        p->cdDashPunch = 80;
        p->vx = (float)p->facing * 9.0f;
        PlaySpecial();
    }
}

void startAttack(Player *p, int state, int duration, int cdField)
{
    p->state = state;
    p->frame = 0;
    p->attackTimer = duration;
    p->hasHitThisAttack = false;
    beginBlend(p);
    (void)cdField;
}

/* attack ringan boleh di-cancel (mis. ke dash/jump) hanya pada beberapa
   frame terakhir durasinya -- mencegah "cancel sembarang waktu" yang
   membuat game terasa lepas kendali, tapi tetap memberi rasa responsif */
bool canCancelAttack(Player *p)
{
    bool isCancelable = (p->state == ST_PUNCH_LIGHT || p->state == ST_KICK_LIGHT ||
                          p->state == ST_PUNCH_HEAVY || p->state == ST_KICK_HEAVY);
    if (!isCancelable) return false;
    return p->attackTimer <= CANCEL_WINDOW;
}

/* =======================================================================
   ====================   I N P U T   /   F I S I K A   ====================
   ======================================================================= */
void handlePlayerInput()
{
    bool locked = (p1.state == ST_HIT || p1.state == ST_GUARD_HIT ||
                   p1.state == ST_KO  || p1.state == ST_WIN || p1.state == ST_LOSE ||
                   p1.state == ST_DASH || p1.state == ST_BACK_DASH || p1.state == ST_AIR_DASH);

    bool attacking = (p1.state == ST_PUNCH_LIGHT || p1.state == ST_PUNCH_HEAVY ||
                       p1.state == ST_KICK_LIGHT  || p1.state == ST_KICK_HEAVY ||
                       p1.state == ST_AIR_ATTACK   || p1.state == ST_SPECIAL   ||
                       p1.state == ST_SUPER);

    /* cancel window: attack ringan di ujung durasinya bisa langsung
       dibatalkan ke dash bila SPACE ditekan (dash cancel) */
    if (attacking && canCancelAttack(&p1) && keys[(unsigned char)' '] && p1.dashCooldown <= 0)
    {
        p1.isDashing = true;
        p1.dashTimer = DUR_DASH;
        p1.vx = DASH_SPEED * (float)p1.facing;
        p1.dashCooldown = 30;
        startAttack(&p1, ST_DASH, DUR_DASH, 0); /* startAttack dipakai generik utk set frame+blend */
        p1.state = ST_DASH;
        attacking = false;
    }

    p1.vx = (p1.isDashing || p1.isAirDashing) ? p1.vx : p1.vx;
    p1.isBlocking = false;

    if (!locked && !attacking)
    {
        bool left  = keys[(unsigned char)'a'] || keys[(unsigned char)'A'];
        bool right = keys[(unsigned char)'d'] || keys[(unsigned char)'D'];
        bool down  = keys[(unsigned char)'s'] || keys[(unsigned char)'S'];
        bool up    = keys[(unsigned char)'w'] || keys[(unsigned char)'W'];

        /* deteksi double-tap untuk dash / back dash */
        if (right && !keysPrev[(unsigned char)'d'] && !keysPrev[(unsigned char)'D'])
            pushInputEvent(&p1, 'D');
        if (left && !keysPrev[(unsigned char)'a'] && !keysPrev[(unsigned char)'A'])
            pushInputEvent(&p1, 'A');
        if (down && !keysPrev[(unsigned char)'s'] && !keysPrev[(unsigned char)'S'])
            pushInputEvent(&p1, 'S');

        char fwdPat[2] = { 'D', 'D' };
        char bwdPat[2] = { 'A', 'A' };

        /* --- di udara: air dash / air control, bukan dash tanah --- */
        if (p1.isAirborne)
        {
            float accel = AIR_ACCEL;
            if (left)  p1.vx = clampf(p1.vx - accel, -RUN_SPEED, RUN_SPEED);
            if (right) p1.vx = clampf(p1.vx + accel, -RUN_SPEED, RUN_SPEED);
            if (!left && !right) p1.vx *= AIR_DRAG;

            /* fast fall: tahan S di udara supaya turun cepat */
            if (down && p1.vy < 0.0f && !p1.fastFalling)
            {
                p1.fastFalling = true;
                p1.vy = FASTFALL_VY;
            }

            /* double jump */
            if (up && !keysPrev[(unsigned char)'w'] && !keysPrev[(unsigned char)'W'] &&
                p1.jumpsUsed < 1)
            {
                p1.vy = DOUBLEJUMP_FORCE;
                p1.jumpsUsed++;
                p1.fastFalling = false;
                spawnRing(p1.x, p1.y + 50.0f);
                PlayJump();
            }

            /* air dash (sekali per airborne) via SPACE */
            if (keys[(unsigned char)' '] && !keysPrev[(unsigned char)' '] && !p1.airDashUsed)
            {
                p1.isAirDashing = true;
                p1.airDashUsed = true;
                p1.dashTimer = DUR_DASH;
                p1.vx = AIRDASH_SPEED * (float)p1.facing;
                p1.vy = clampf(p1.vy, -2.0f, 2.0f);
                p1.state = ST_AIR_DASH; p1.frame = 0;
                beginBlend(&p1);
                spawnAfterImage(&p1);
            }
        }
        else if (right && !keysPrev[(unsigned char)'d'] && !keysPrev[(unsigned char)'D'] &&
            p1.dashCooldown <= 0 && matchMotion(&p1, fwdPat, 2))
        {
            p1.isDashing = true;
            p1.dashTimer = DUR_DASH;
            p1.vx = DASH_SPEED * (float)p1.facing;
            p1.dashCooldown = 30;
            p1.state = ST_DASH; p1.frame = 0;
            beginBlend(&p1);
        }
        else if (left && !keysPrev[(unsigned char)'a'] && !keysPrev[(unsigned char)'A'] &&
                 p1.dashCooldown <= 0 && matchMotion(&p1, bwdPat, 2))
        {
            p1.isBackDashing = true;
            p1.dashTimer = DUR_BACKDASH;
            p1.vx = -BACKDASH_SPEED * (float)p1.facing;
            p1.dashCooldown = 30;
            p1.state = ST_BACK_DASH; p1.frame = 0;
            beginBlend(&p1);
        }
        else if (keys[(unsigned char)' '] && p1.dashCooldown <= 0)
        {
            p1.isDashing = true;
            p1.dashTimer = DUR_DASH;
            p1.vx = DASH_SPEED * (float)p1.facing;
            p1.dashCooldown = 30;
            p1.state = ST_DASH; p1.frame = 0;
            beginBlend(&p1);
        }
        else if (down && !p1.isAirborne)
        {
            p1.isCrouching = true;
            if (p1.state != ST_CROUCH) beginBlend(&p1);
            p1.state = ST_CROUCH;
            /* tahan S berfungsi ganda sebagai block bila lawan menyerang dekat */
            p1.isBlocking = true;
        }
        else
        {
            p1.isCrouching = false;
            /* friksi tanah: tanpa input, vx meluruh halus, bukan langsung 0 */
            if (!left && !right) p1.vx *= GROUND_FRICTION;
            if (left)  { p1.vx = -MOVE_SPEED; p1.facing = -1; }
            if (right) { p1.vx =  MOVE_SPEED; p1.facing =  1; }

            if (up && !p1.isAirborne)
            {
                /* short-hop vs long jump: track berapa lama W ditahan
                   sebelum lepas -- disederhanakan jadi tap=short, hold=full */
                p1.vy = JUMP_FORCE;
                p1.isAirborne = true;
                p1.jumpsUsed = 0;
                p1.airDashUsed = false;
                p1.fastFalling = false;
                p1.state = ST_JUMP; p1.frame = 0;
                beginBlend(&p1);
                spawnParticle(PT_DUST, p1.x, GROUND_Y, 6);
                PlayJump();
            }
        }

        /* -------- tombol serangan -------- */
        if (keys[(unsigned char)'j'] && !keysPrev[(unsigned char)'j'] &&
            p1.cdLight <= 0)
        {
            pushInputEvent(&p1, 'J');
            detectCombo(&p1, 'J');
            int before = p1.state;
            detectSpecialMoves(&p1, 'J');
            if (p1.state == before)
            {
                startAttack(&p1, p1.isAirborne ? ST_AIR_ATTACK : ST_PUNCH_LIGHT,
                            p1.isAirborne ? DUR_AIR : DUR_PLIGHT, 0);
                PlayPunch();
            }
            p1.cdLight = 6;
        }
        else if (keys[(unsigned char)'u'] && !keysPrev[(unsigned char)'u'] && p1.cdHeavy <= 0)
        {
            startAttack(&p1, ST_PUNCH_HEAVY, DUR_PHEAVY, 0);
            p1.cdHeavy = 10;
            PlayPunch();
        }
        else if (keys[(unsigned char)'k'] && !keysPrev[(unsigned char)'k'] && p1.cdKickL <= 0)
        {
            pushInputEvent(&p1, 'K');
            detectCombo(&p1, 'K');
            int before = p1.state;
            detectSpecialMoves(&p1, 'K');
            if (p1.state == before)
            {
                startAttack(&p1, p1.isAirborne ? ST_AIR_ATTACK : ST_KICK_LIGHT,
                            p1.isAirborne ? DUR_AIR : DUR_KLIGHT, 0);
                PlayKick();
            }
            p1.cdKickL = 8;
        }
        else if (keys[(unsigned char)'i'] && !keysPrev[(unsigned char)'i'] && p1.cdKickH <= 0)
        {
            startAttack(&p1, ST_KICK_HEAVY, DUR_KHEAVY, 0);
            p1.cdKickH = 12;
            PlayKick();
        }
        else if (keys[(unsigned char)'l'] && !keysPrev[(unsigned char)'l'] && p1.energy >= MAX_ENERGY)
        {
            startAttack(&p1, ST_SUPER, DUR_SUPER, 0);
            p1.energy = 0;
            flashAlpha = 0.85f;
            camZoomTarget = 1.28f;
            camShakeTimer = 20;
            slowMoTimer = 24;
            spawnParticle(PT_EXPLOSION, p1.x + p1.facing * 50.0f, p1.y + 60.0f, 20);
            PlaySuper();
        }
    }
    else if (attacking && !canCancelAttack(&p1))
    {
        /* selama attack belum masuk cancel window, gerak tetap terkunci
           tapi buffer input tetap direkam supaya combo lanjut terasa
           responsif segera setelah window terbuka */
        if (keys[(unsigned char)'j'] && !keysPrev[(unsigned char)'j']) pushInputEvent(&p1, 'J');
        if (keys[(unsigned char)'k'] && !keysPrev[(unsigned char)'k']) pushInputEvent(&p1, 'K');
    }

    /* training reset */
    if (isTrainingMode && keys[(unsigned char)'f'] && !keysPrev[(unsigned char)'f'])
    {
        resetPlayerRound(&p1, 320.0f, true);
        resetPlayerRound(&p2, 960.0f, false);
    }
}

void physicsStep(Player *p)
{
    int prevState = p->state;

    /* --- horizontal --- */
    p->x += p->vx;
    p->x = clampf(p->x, ARENA_LEFT, ARENA_RIGHT);

    /* --- vertikal / gravitasi --- */
    if (p->isAirborne || p->y > GROUND_Y)
    {
        p->y += p->vy;
        p->vy -= GRAVITY;
        if (p->isAirborne) p->vx *= AIR_DRAG; /* air resistance ringan */

        if (p->state != ST_JUMP && p->state != ST_FALL &&
            p->state != ST_AIR_ATTACK && p->state != ST_SPECIAL && p->state != ST_SUPER &&
            p->state != ST_HIT && p->state != ST_AIR_DASH)
        {
            p->state = (p->vy > 0.0f) ? ST_JUMP : ST_FALL;
            p->frame = 0;
        }
        else if ((p->state == ST_JUMP || p->state == ST_FALL) && p->vy <= 0.0f)
        {
            p->state = ST_FALL;
        }

        if (p->y <= GROUND_Y)
        {
            p->y = GROUND_Y;
            p->vy = 0.0f;
            p->isAirborne = false;
            p->jumpsUsed = 0;
            p->airDashUsed = false;
            p->fastFalling = false;
            spawnParticle(PT_DUST, p->x, GROUND_Y, 8);
            if (p->state != ST_KO)
            {
                p->state = ST_LAND;
                p->frame = 0;
                p->landTimer = DUR_LAND;
            }
        }
    }

    /* --- dash / back dash / air dash timer --- */
    if (p->isDashing || p->isBackDashing || p->isAirDashing)
    {
        if (gFrameCount % 2 == 0) spawnAfterImage(p);
        p->dashTimer--;
        if (p->dashTimer <= 0)
        {
            p->isDashing = false;
            p->isBackDashing = false;
            p->isAirDashing = false;
            p->vx *= 0.4f; /* dash berhenti dengan sedikit momentum, bukan patah */
            if (p->state == ST_DASH || p->state == ST_BACK_DASH || p->state == ST_AIR_DASH)
            {
                p->state = p->isAirborne ? ST_FALL : ST_IDLE;
                p->frame = 0;
            }
        }
    }

    /* --- knockback melengkung (parabola) sedang berlangsung --- */
    if (p->inKnockback)
    {
        p->x += p->kbVx;
        p->kbVx *= 0.9f;
        if (fabs(p->kbVx) < 0.3f) p->inKnockback = false;
        p->x = clampf(p->x, ARENA_LEFT, ARENA_RIGHT);
    }

    /* --- transisi keluar dari LAND / CROUCH secara natural --- */
    if (p->state == ST_LAND)
    {
        p->landTimer--;
        if (p->landTimer <= 0) { p->state = ST_IDLE; p->frame = 0; beginBlend(p); }
    }
    if (p->state == ST_CROUCH && !p->isCrouching)
    {
        p->state = ST_IDLE; p->frame = 0; beginBlend(p);
    }

    /* --- state gerak dasar (idle/walk/run) bila tidak sedang sibuk --- */
    bool busy = (p->state == ST_PUNCH_LIGHT || p->state == ST_PUNCH_HEAVY ||
                 p->state == ST_KICK_LIGHT  || p->state == ST_KICK_HEAVY  ||
                 p->state == ST_AIR_ATTACK   || p->state == ST_HIT        ||
                 p->state == ST_GUARD_HIT    || p->state == ST_SPECIAL    ||
                 p->state == ST_SUPER || p->state == ST_KO || p->state == ST_WIN ||
                 p->state == ST_LOSE || p->state == ST_JUMP || p->state == ST_FALL ||
                 p->state == ST_LAND || p->state == ST_CROUCH ||
                 p->state == ST_DASH || p->state == ST_BACK_DASH || p->state == ST_AIR_DASH ||
                 p->state == ST_BLOCK);

    if (!busy)
    {
        float spd = (float)fabs(p->vx);
        int newState = (spd > 5.5f) ? ST_RUN : (spd > 0.1f ? ST_WALK : ST_IDLE);
        if (newState != p->state) { p->state = newState; }
    }

    if (p->state != prevState) beginBlend(p);

    /* --- energy naik pelan saat idle/gerak (regen kecil) --- */
    if (!isTrainingMode || !trainInfEnergy)
    {
        if (p->energy < MAX_ENERGY && gFrameCount % 30 == 0) p->energy += 1;
    }
    else
    {
        p->energy = MAX_ENERGY;
    }
    if (isTrainingMode && trainInfHP) p->health = MAX_HEALTH;

    /* --- lerp bar tampilan agar halus --- */
    p->displayHealth = lerp(p->displayHealth, (float)p->health, 0.12f);
    p->displayEnergy = lerp(p->displayEnergy, (float)p->energy, 0.15f);

    p->frame++;
}

void attackSystem(Player *p, Player *opp)
{
    (void)opp;
    bool attacking = (p->state == ST_PUNCH_LIGHT || p->state == ST_PUNCH_HEAVY ||
                       p->state == ST_KICK_LIGHT  || p->state == ST_KICK_HEAVY ||
                       p->state == ST_AIR_ATTACK   || p->state == ST_SPECIAL   ||
                       p->state == ST_SUPER);
    if (attacking)
    {
        p->attackTimer--;
        if (p->attackTimer <= 0)
        {
            p->state = p->isAirborne ? ST_FALL : ST_IDLE;
            p->frame = 0;
            beginBlend(p);
        }
    }

    if (p->state == ST_HIT || p->state == ST_GUARD_HIT)
    {
        p->hitTimer--;
        if (p->hitTimer <= 0)
        {
            p->state = p->isAirborne ? ST_FALL : ST_IDLE;
            p->frame = 0;
            beginBlend(p);
        }
    }

    if (p->cdLight > 0)     p->cdLight--;
    if (p->cdHeavy > 0)     p->cdHeavy--;
    if (p->cdKickL > 0)     p->cdKickL--;
    if (p->cdKickH > 0)     p->cdKickH--;
    if (p->cdFireball > 0)  p->cdFireball--;
    if (p->cdUppercut > 0)  p->cdUppercut--;
    if (p->cdDashPunch > 0) p->cdDashPunch--;
    if (p->dashCooldown > 0) p->dashCooldown--;

    if (p->comboTimer > 0)
    {
        p->comboTimer--;
        if (p->comboTimer == 0) p->comboStep = 0;
    }
    if (p->comboDisplayTimer > 0) p->comboDisplayTimer--;
    else p->comboHitCount = 0;
}

/* =======================================================================
   ==========================   E N E M Y   A I   ==========================
   ======================================================================= */
void enemyAI()
{
    if (isTrainingMode && trainAIOff) { p2.vx = 0.0f; return; }
    if (p2.state == ST_KO || p2.state == ST_HIT || p2.state == ST_GUARD_HIT ||
        p2.state == ST_WIN || p2.state == ST_LOSE)
    {
        p2.vx = 0.0f;
        return;
    }

    bool attacking = (p2.state == ST_PUNCH_LIGHT || p2.state == ST_PUNCH_HEAVY ||
                       p2.state == ST_KICK_LIGHT  || p2.state == ST_KICK_HEAVY ||
                       p2.state == ST_AIR_ATTACK   || p2.state == ST_SPECIAL   ||
                       p2.state == ST_SUPER || p2.state == ST_DASH || p2.state == ST_BACK_DASH);
    if (attacking) return;

    float dist = p1.x - p2.x;
    p2.facing = (dist < 0.0f) ? -1 : 1;

    /* mode agresif/defensif berdasarkan rasio HP -- AI makin defensif
       ketika tertinggal jauh, makin agresif ketika unggul jauh */
    float hpRatio = (float)p2.health / (float)MAX_HEALTH - (float)p1.health / (float)MAX_HEALTH;
    p2.aiAggroMode = (hpRatio > -0.15f);

    /* reaksi & agresivitas tergantung level kesulitan */
    int reactMin = 22, reactRange = 20;
    int atkChance = 35;
    if (p2.aiLevel == 1) { reactMin = 34; reactRange = 30; atkChance = 22; }
    if (p2.aiLevel == 3) { reactMin = 10; reactRange = 10; atkChance = 55; }
    if (!p2.aiAggroMode) atkChance = atkChance * 2 / 3; /* lebih hati-hati saat tertinggal */

    p2.isBlocking = false;

    if (p2.aiThinkTimer <= 0)
    {
        p2.aiThinkTimer = reactMin + rand() % (reactRange + 1);

        float ad = (float)fabs(dist);

        if (ad > ATTACK_RANGE * 2.2f)
        {
            /* jauh: mendekat, kadang dash jika hard */
            p2.vx = (dist > 0.0f) ? RUN_SPEED * 0.75f : -RUN_SPEED * 0.75f;
            if (p2.aiLevel == 3 && p2.dashCooldown <= 0 && rand() % 100 < 20)
            {
                p2.isDashing = true;
                p2.dashTimer = DUR_DASH;
                p2.vx = DASH_SPEED * (float)p2.facing;
                p2.dashCooldown = 30;
                p2.state = ST_DASH; p2.frame = 0;
                beginBlend(&p2);
            }
        }
        else if (ad > ATTACK_RANGE)
        {
            p2.vx = (dist > 0.0f) ? MOVE_SPEED : -MOVE_SPEED;

            /* sesekali melompat menyerang dari udara */
            if (!p2.isAirborne && rand() % 100 < (10 + p2.aiLevel * 5))
            {
                p2.vy = JUMP_FORCE;
                p2.isAirborne = true;
                p2.jumpsUsed = 0;
                p2.airDashUsed = false;
                spawnParticle(PT_DUST, p2.x, GROUND_Y, 6);
            }
        }
        else
        {
            /* sudah dalam jangkauan */
            int roll = rand() % 100;

            if (p1.state == ST_PUNCH_LIGHT || p1.state == ST_PUNCH_HEAVY ||
                p1.state == ST_KICK_LIGHT  || p1.state == ST_KICK_HEAVY)
            {
                /* lawan sedang menyerang: block, counter, atau (hard) fake-out
                   dengan mundur sedikit sebelum balas -- variasi supaya tidak
                   1 pola saja */
                if (roll < 20 + p2.aiLevel * 12)
                {
                    p2.isBlocking = true;
                    p2.vx = 0.0f;
                }
                else if (p2.aiLevel >= 2 && roll < 20 + p2.aiLevel * 12 + 25)
                {
                    /* counter attack cepat setelah block-punish sederhana */
                    if (p2.cdKickL <= 0)
                    {
                        startAttack(&p2, ST_KICK_LIGHT, DUR_KLIGHT, 0);
                        p2.cdKickL = 8;
                    }
                }
                else if (p2.aiLevel == 3 && roll < 20 + p2.aiLevel * 12 + 25 + 10)
                {
                    /* feint: mundur sedikit, tidak menyerang giliran ini */
                    p2.vx = (dist > 0.0f) ? -MOVE_SPEED * 0.6f : MOVE_SPEED * 0.6f;
                }
            }
            else if (roll < atkChance)
            {
                int pick = rand() % 5;
                if (p1.isAirborne && p2.aiLevel >= 2)
                {
                    /* air combo bila lawan di udara */
                    startAttack(&p2, ST_AIR_ATTACK, DUR_AIR, 0);
                }
                else if (pick == 0 && p2.cdLight <= 0)
                {
                    startAttack(&p2, ST_PUNCH_LIGHT, DUR_PLIGHT, 0);
                    p2.cdLight = 6;
                }
                else if (pick == 1 && p2.cdKickL <= 0)
                {
                    startAttack(&p2, ST_KICK_LIGHT, DUR_KLIGHT, 0);
                    p2.cdKickL = 8;
                }
                else if (pick == 2 && p2.cdHeavy <= 0)
                {
                    startAttack(&p2, ST_PUNCH_HEAVY, DUR_PHEAVY, 0);
                    p2.cdHeavy = 10;
                }
                else if (pick == 3 && p2.cdFireball <= 0 && p2.aiLevel >= 2)
                {
                    startAttack(&p2, ST_SPECIAL, DUR_SPECIAL, 0);
                    p2.cdFireball = 75;
                    spawnParticle(PT_FIRE, p2.x + p2.facing * 40.0f, p2.y + 70.0f, 10);
                }
                else if (p2.energy >= MAX_ENERGY && p2.aiLevel == 3 && pick == 4)
                {
                    startAttack(&p2, ST_SUPER, DUR_SUPER, 0);
                    p2.energy = 0;
                    flashAlpha = 0.85f;
                    camShakeTimer = 20;
                    slowMoTimer = 24;
                    spawnParticle(PT_EXPLOSION, p2.x + p2.facing * 50.0f, p2.y + 60.0f, 20);
                }
                else if (p2.cdKickH <= 0)
                {
                    startAttack(&p2, ST_KICK_HEAVY, DUR_KHEAVY, 0);
                    p2.cdKickH = 12;
                }
            }
            else
            {
                /* menjauh sedikit untuk mengatur jarak (evasive) */
                p2.vx = (dist > 0.0f) ? -MOVE_SPEED * 0.4f : MOVE_SPEED * 0.4f;
            }
        }
    }
    else
    {
        p2.aiThinkTimer--;
    }
}

/* =======================================================================
   ===========================   C O L L I S I O N   =======================
   ======================================================================= */
void applyHit(Player *attacker, Player *defender, int dmg, bool isSpecial, bool isSuper)
{
    bool guarded = defender->isBlocking &&
                   ((attacker->x > defender->x && defender->facing == -1) ||
                    (attacker->x < defender->x && defender->facing == 1));

    globalHitStop = HITSTOP_FRAMES;
    defender->tookNoDamage = false;

    if (guarded && !isSuper)
    {
        int chip = dmg / 4;
        if (chip < 1) chip = 1;
        defender->health -= chip;
        if (defender->health < 0) defender->health = 0;

        defender->state = ST_GUARD_HIT;
        defender->frame = 0;
        defender->hitTimer = DUR_GUARDHIT;
        beginBlend(defender);

        spawnParticle(PT_BLOCKSPARK, defender->x + (attacker->facing) * 22.0f,
                      defender->y + 80.0f, 6);
        PlayBlock();
        camShakeTimer = 4;
    }
    else
    {
        defender->health -= dmg;
        if (defender->health < 0) defender->health = 0;

        defender->state = ST_HIT;
        defender->frame = 0;
        defender->hitTimer = DUR_HIT;
        beginBlend(defender);

        /* knockback melengkung: dorongan instan + peluruhan (parabola x,
           sementara y sudah diurus gravitasi normal bila di udara) */
        float push = isSuper ? 30.0f : (isSpecial ? 22.0f : 14.0f);
        defender->inKnockback = true;
        defender->kbVx = (attacker->facing) * push * 0.5f;
        defender->x += (attacker->facing) * push;
        defender->x = clampf(defender->x, ARENA_LEFT, ARENA_RIGHT);

        if (defender->isAirborne)
        {
            /* air combo: sedikit dorongan ke atas supaya bisa dijuggle */
            defender->vy = 4.0f;
        }
        else if (isSuper || (isSpecial && dmg >= DMG_UPPERCUT))
        {
            /* ground bounce ringan untuk hit berat/super */
            defender->vy = 6.5f;
            defender->isAirborne = true;
        }

        spawnParticle(PT_SPARK, defender->x, defender->y + 80.0f, isSuper ? 24 : (isSpecial ? 14 : 8));
        spawnRing(defender->x, defender->y + 75.0f);
        spawnDamageNumber(defender->x, defender->y + 130.0f, dmg, isSuper || isSpecial);

        flashAlpha = isSuper ? 0.6f : 0.2f;
        camShakeTimer = isSuper ? 18 : (isSpecial ? 10 : 6);
        if (isSuper) slowMoTimer = 14;

        /* energy meter naik saat menyerang & saat terkena serangan */
        attacker->energy += isSuper ? 0 : (isSpecial ? 6 : 3);
        if (attacker->energy > MAX_ENERGY) attacker->energy = MAX_ENERGY;
        defender->energy += 4;
        if (defender->energy > MAX_ENERGY) defender->energy = MAX_ENERGY;

        /* combo counter (jumlah hit yang sudah kena ke lawan) */
        attacker->comboHitCount++;
        attacker->comboDisplayTimer = 60;
        if (attacker->comboHitCount == 10) { pushToast("10 HIT COMBO!"); PlayComboSound(); }

        if (defender->health <= 0)
        {
            defender->state = ST_KO;
            defender->frame = 0;
            attacker->state = ST_WIN;
            attacker->frame = 0;
            beginBlend(defender);
            beginBlend(attacker);
            winnerId = (attacker == &p1) ? 1 : 2;
            roundPhase = RP_KO;
            roundPhaseTimer = 0;
            camZoomTarget = 1.25f;
            slowMoTimer = 30;
            spawnParticle(PT_EXPLOSION, defender->x, defender->y + 60.0f, 16);
            spawnRing(defender->x, defender->y + 60.0f);
        }
    }
}

void collisionCheck()
{
    /* --- serangan P1 -> P2 --- */
    bool p1Attacking = (p1.state == ST_PUNCH_LIGHT || p1.state == ST_PUNCH_HEAVY ||
                         p1.state == ST_KICK_LIGHT  || p1.state == ST_KICK_HEAVY ||
                         p1.state == ST_AIR_ATTACK   || p1.state == ST_SPECIAL   ||
                         p1.state == ST_SUPER);
    if (p1Attacking && !p1.hasHitThisAttack && p2.state != ST_KO)
    {
        float atkW = 40.0f;
        int dmg = DMG_PLIGHT;
        bool special = false, super = false;
        switch (p1.state)
        {
        case ST_PUNCH_LIGHT: dmg = DMG_PLIGHT; atkW = 34.0f; break;
        case ST_PUNCH_HEAVY: dmg = DMG_PHEAVY; atkW = 42.0f; break;
        case ST_KICK_LIGHT:  dmg = DMG_KLIGHT; atkW = 40.0f; break;
        case ST_KICK_HEAVY:  dmg = DMG_KHEAVY; atkW = 48.0f; break;
        case ST_AIR_ATTACK:  dmg = DMG_AIR;    atkW = 38.0f; break;
        case ST_SPECIAL:
            special = true;
            if (p1.cdUppercut > 85)      dmg = DMG_UPPERCUT;
            else if (p1.cdDashPunch > 75) dmg = DMG_DASHPUNCH;
            else                           dmg = DMG_FIREBALL;
            atkW = 55.0f;
            break;
        case ST_SUPER: dmg = DMG_SUPER; atkW = 70.0f; super = true; break;
        }

        /* hitbox hanya aktif setelah startup singkat & sebelum recovery */
        bool activeFrame = (p1.frame > 3);
        if (activeFrame)
        {
            float atkX = (p1.facing == 1) ? (p1.x + 25.0f) : (p1.x - 25.0f - atkW);
            float bodyLeft = p2.x - p2.width / 2.0f;
            float bodyRight = p2.x + p2.width / 2.0f;

            if (atkX < bodyRight && (atkX + atkW) > bodyLeft)
            {
                applyHit(&p1, &p2, dmg, special, super);
                p1.hasHitThisAttack = true;
            }
        }
    }

    /* --- serangan P2 -> P1 --- */
    bool p2Attacking = (p2.state == ST_PUNCH_LIGHT || p2.state == ST_PUNCH_HEAVY ||
                         p2.state == ST_KICK_LIGHT  || p2.state == ST_KICK_HEAVY ||
                         p2.state == ST_AIR_ATTACK   || p2.state == ST_SPECIAL   ||
                         p2.state == ST_SUPER);
    if (p2Attacking && !p2.hasHitThisAttack && p1.state != ST_KO)
    {
        float atkW = 40.0f;
        int dmg = DMG_PLIGHT;
        bool special = false, super = false;
        switch (p2.state)
        {
        case ST_PUNCH_LIGHT: dmg = DMG_PLIGHT; atkW = 34.0f; break;
        case ST_PUNCH_HEAVY: dmg = DMG_PHEAVY; atkW = 42.0f; break;
        case ST_KICK_LIGHT:  dmg = DMG_KLIGHT; atkW = 40.0f; break;
        case ST_KICK_HEAVY:  dmg = DMG_KHEAVY; atkW = 48.0f; break;
        case ST_AIR_ATTACK:  dmg = DMG_AIR;    atkW = 38.0f; break;
        case ST_SPECIAL:     dmg = DMG_FIREBALL; atkW = 55.0f; special = true; break;
        case ST_SUPER:       dmg = DMG_SUPER; atkW = 70.0f; super = true; break;
        }

        bool activeFrame = (p2.frame > 3);
        if (activeFrame)
        {
            float atkX = (p2.facing == 1) ? (p2.x + 25.0f) : (p2.x - 25.0f - atkW);
            float bodyLeft = p1.x - p1.width / 2.0f;
            float bodyRight = p1.x + p1.width / 2.0f;

            if (atkX < bodyRight && (atkX + atkW) > bodyLeft)
            {
                applyHit(&p2, &p1, dmg, special, super);
                p2.hasHitThisAttack = true;
            }
        }
    }

    /* --- push-apart supaya kedua karakter tidak saling tembus (juga
       berfungsi sebagai "corner push" karena arena dibatasi clampf) --- */
    float minDist = 46.0f;
    float d = p2.x - p1.x;
    if (fabs(d) < minDist && p1.state != ST_KO && p2.state != ST_KO)
    {
        float overlap = (minDist - (float)fabs(d)) * 0.5f;
        if (d >= 0) { p1.x -= overlap; p2.x += overlap; }
        else        { p1.x += overlap; p2.x -= overlap; }
        p1.x = clampf(p1.x, ARENA_LEFT, ARENA_RIGHT);
        p2.x = clampf(p2.x, ARENA_LEFT, ARENA_RIGHT);
    }
}

/* =======================================================================
   ============================   K A M E R A   =============================
   ======================================================================= */
void updateCamera()
{
    float midX = (p1.x + p2.x) * 0.5f;
    camX = lerp(camX, midX - WIN_W / 2.0f, 0.08f);
    camX = clampf(camX, -80.0f, 260.0f);

    float dist = (float)fabs(p1.x - p2.x);
    float wantZoom = 1.15f - clampf((dist - 150.0f) / 900.0f, 0.0f, 0.28f);
    if (camZoomTarget > 1.2f)
    {
        /* sedang dalam efek zoom-in super/KO, biarkan meluruh sendiri */
        camZoomTarget = lerp(camZoomTarget, wantZoom, 0.02f);
    }
    else
    {
        camZoomTarget = wantZoom;
    }
    camZoom = lerp(camZoom, camZoomTarget, 0.06f);

    if (camShakeTimer > 0)
    {
        camShakeTimer--;
        camShakeX = ((float)(rand() % 100) / 100.0f - 0.5f) * 10.0f;
        camShakeY = ((float)(rand() % 100) / 100.0f - 0.5f) * 10.0f;
    }
    else { camShakeX = 0.0f; camShakeY = 0.0f; }

    if (flashAlpha > 0.0f)
    {
        flashAlpha -= 0.06f;
        if (flashAlpha < 0.0f) flashAlpha = 0.0f;
    }

    if (slowMoTimer > 0) { slowMoTimer--; timeScale = 0.35f; }
    else                  { timeScale = 1.0f; }
}

/* =======================================================================
   ===========================   A R E N A   ================================
   Parallax 5 layer: langit, gedung, lampu, penonton, lantai
   ======================================================================= */
void drawBackground()
{
    int i;

    /* Layer 1: langit malam gradasi */
    glBegin(GL_QUADS);
        glColor3f(0.02f, 0.02f, 0.10f);
        glVertex2f(-300.0f, WIN_H + 400.0f);
        glVertex2f(WIN_W + 300.0f, WIN_H + 400.0f);
        glColor3f(0.15f, 0.09f, 0.26f);
        glVertex2f(WIN_W + 300.0f, GROUND_Y + 150.0f);
        glVertex2f(-300.0f, GROUND_Y + 150.0f);
    glEnd();

    glColor3f(0.95f, 0.95f, 0.8f);
    drawCircle(1000.0f - camX * 0.05f, 560.0f, 34.0f, 24);

    glColor3f(1.0f, 1.0f, 1.0f);
    for (i = 0; i < 40; i++)
    {
        float sx = (float)((i * 157) % (WIN_W + 600)) - 300.0f - camX * 0.08f;
        float sy = 340.0f + (float)((i * 83) % 260);
        glPointSize(2.0f);
        glBegin(GL_POINTS);
            glVertex2f(sx, sy);
        glEnd();
    }

    /* Layer 2: gedung jauh */
    for (i = -2; i < 10; i++)
    {
        float bx = i * 170.0f - camX * 0.15f;
        float bh = 170.0f + (float)((i * 53 + 200) % 110);
        glColor3f(0.07f, 0.07f, 0.15f);
        drawRect(bx, GROUND_Y + bh / 2.0f + 40.0f, 120.0f, bh);
        glColor3f(0.85f, 0.8f, 0.4f);
        drawRect(bx - 30.0f, GROUND_Y + 60.0f + (float)(i * 6), 8.0f, 8.0f);
        drawRect(bx + 15.0f, GROUND_Y + 110.0f, 8.0f, 8.0f);
    }

    /* Layer 3: lampu kota / gedung dekat */
    for (i = -2; i < 8; i++)
    {
        float bx = i * 240.0f - camX * 0.32f;
        float bh = 120.0f + (float)((i * 61 + 300) % 80);
        glColor3f(0.045f, 0.045f, 0.1f);
        drawRect(bx, GROUND_Y + bh / 2.0f + 15.0f, 160.0f, bh);
        glColor3f(1.0f, 0.65f, 0.2f);
        drawRect(bx - 45.0f, GROUND_Y + 40.0f, 10.0f, 10.0f);
        drawRect(bx - 10.0f, GROUND_Y + 72.0f, 10.0f, 10.0f);
        drawRect(bx + 25.0f, GROUND_Y + 34.0f, 10.0f, 10.0f);
        drawRect(bx + 55.0f, GROUND_Y + 92.0f, 10.0f, 10.0f);
    }

    /* Layer 4: penonton (silhouette kotak-kotak kecil di belakang pagar) */
    glColor3f(0.03f, 0.03f, 0.05f);
    drawRect(WIN_W / 2.0f - camX * 0.5f, GROUND_Y + 18.0f, WIN_W + 700.0f, 30.0f);
    for (i = -4; i < 24; i++)
    {
        float hx = i * 34.0f - camX * 0.5f;
        float bob = (float)sin((gFrameCount + i * 13) * 0.05f) * 3.0f;
        glColor3f(0.08f + (float)((i*17)%10) * 0.01f, 0.06f, 0.10f);
        drawCircle(hx, GROUND_Y + 34.0f + bob, 8.0f, 10);
    }

    /* tiang lampu jalan foreground */
    for (i = 0; i < 4; i++)
    {
        float lx = 100.0f + i * 380.0f - camX * 0.65f;
        glColor3f(0.02f, 0.02f, 0.02f);
        drawRect(lx, GROUND_Y + 60.0f, 7.0f, 120.0f);
        glColor3f(1.0f, 0.95f, 0.6f);
        drawCircle(lx, GROUND_Y + 122.0f, 11.0f, 16);
    }
}

void drawArena()
{
    int i;
    /* Layer 5: lantai */
    glColor3f(0.17f, 0.15f, 0.19f);
    drawRect(WIN_W / 2.0f - camX * 0.9f, GROUND_Y / 2.0f, WIN_W + 900.0f, GROUND_Y);

    glColor3f(0.10f, 0.09f, 0.12f);
    for (i = -6; i < 24; i++)
    {
        float lx = i * 90.0f - camX * 0.9f;
        drawRect(lx, 6.0f, 60.0f, 4.0f);
    }

    glColor3f(0.4f, 0.05f, 0.05f);
    drawRect(WIN_W / 2.0f - camX * 0.9f, GROUND_Y, WIN_W + 900.0f, 3.0f);
}

/* =======================================================================
   ===============================   H U D   =================================
   ======================================================================= */
void drawHealthBar(float x, float y, Player *p, bool flipRight)
{
    float w = 340.0f, h = 24.0f;
    float pct = clampf(p->displayHealth / (float)MAX_HEALTH, 0.0f, 1.0f);
    float pctReal = clampf((float)p->health / (float)MAX_HEALTH, 0.0f, 1.0f);

    glColor3f(0.15f, 0.02f, 0.02f);
    if (flipRight) drawRect(x - w / 2.0f, y, w, h);
    else            drawRect(x + w / 2.0f, y, w, h);

    /* lapisan "susut" kuning (delta antara real & display) untuk efek modern */
    glColor3f(0.9f, 0.7f, 0.15f);
    if (flipRight) drawRect(x - (w * pct) / 2.0f - (w - w * pct), y, w * pct, h - 4.0f);
    else             drawRect(x + (w * pct) / 2.0f, y, w * pct, h - 4.0f);

    if (pctReal > 0.5f)      glColor3f(0.2f, 0.85f, 0.25f);
    else if (pctReal > 0.25f) glColor3f(0.95f, 0.85f, 0.1f);
    else                       glColor3f(0.9f, 0.15f, 0.15f);

    if (flipRight) drawRect(x - (w * pctReal) / 2.0f - (w - w * pctReal), y, w * pctReal, h - 4.0f);
    else             drawRect(x + (w * pctReal) / 2.0f, y, w * pctReal, h - 4.0f);
}

void drawEnergyBar(float x, float y, Player *p, bool flipRight)
{
    float w = 220.0f, h = 12.0f;
    float pct = clampf(p->displayEnergy / (float)MAX_ENERGY, 0.0f, 1.0f);

    glColor3f(0.05f, 0.05f, 0.15f);
    if (flipRight) drawRect(x - w / 2.0f, y, w, h);
    else             drawRect(x + w / 2.0f, y, w, h);

    if (pct >= 0.999f) glColor3f(1.0f, 0.9f, 0.2f);
    else                 glColor3f(0.2f, 0.55f, 1.0f);

    if (flipRight) drawRect(x - (w * pct) / 2.0f - (w - w * pct), y, w * pct, h - 3.0f);
    else             drawRect(x + (w * pct) / 2.0f, y, w * pct, h - 3.0f);
}

void drawHUD()
{
    char buf[24];

    glColor3f(0.0f, 0.0f, 0.0f);
    drawRect(WIN_W / 2.0f, WIN_H - 36.0f, WIN_W, 90.0f);

    /* portrait sederhana (kotak warna) */
    glColor3f(p1.r, p1.g, p1.b);
    drawRect(46.0f, WIN_H - 30.0f, 40.0f, 40.0f);
    glColor3f(p2.r, p2.g, p2.b);
    drawRect(WIN_W - 46.0f, WIN_H - 30.0f, 40.0f, 40.0f);

    drawHealthBar(78.0f, WIN_H - 16.0f, &p1, false);
    drawHealthBar(WIN_W - 78.0f, WIN_H - 16.0f, &p2, true);
    drawEnergyBar(78.0f, WIN_H - 46.0f, &p1, false);
    drawEnergyBar(WIN_W - 78.0f, WIN_H - 46.0f, &p2, true);

    glColor3f(1.0f, 1.0f, 1.0f);
    drawText(30.0f, WIN_H - 62.0f, p1.name, GLUT_BITMAP_HELVETICA_18);
    drawText(WIN_W - 30.0f - textWidth(p2.name, GLUT_BITMAP_HELVETICA_18), WIN_H - 62.0f,
              p2.name, GLUT_BITMAP_HELVETICA_18);

    /* indikator round menang (bulatan kecil) */
    int i;
    for (i = 0; i < 2; i++)
    {
        glColor3f(i < p1.roundWins ? 1.0f : 0.25f, i < p1.roundWins ? 0.85f : 0.25f, 0.1f);
        drawCircle(30.0f + i * 18.0f, WIN_H - 78.0f, 6.0f, 10);
        glColor3f(i < p2.roundWins ? 1.0f : 0.25f, i < p2.roundWins ? 0.85f : 0.25f, 0.1f);
        drawCircle(WIN_W - 30.0f - i * 18.0f, WIN_H - 78.0f, 6.0f, 10);
    }

    /* timer tengah */
    glColor3f(0.05f, 0.05f, 0.05f);
    drawRect(WIN_W / 2.0f, WIN_H - 30.0f, 64.0f, 42.0f);
    glColor3f(1.0f, 1.0f, 0.25f);
    sprintf(buf, "%02d", matchTimer);
    drawText(WIN_W / 2.0f - 17.0f, WIN_H - 38.0f, buf, GLUT_BITMAP_TIMES_ROMAN_24);

    sprintf(buf, "ROUND %d", currentRound);
    glColor3f(0.8f, 0.8f, 0.85f);
    drawText(WIN_W / 2.0f - textWidth(buf, GLUT_BITMAP_HELVETICA_18) / 2.0f, WIN_H - 8.0f,
              buf, GLUT_BITMAP_HELVETICA_18);

    /* combo counter */
    if (p1.comboHitCount >= 2 && p1.comboDisplayTimer > 0)
    {
        sprintf(buf, "%d HIT COMBO!", p1.comboHitCount);
        glColor3f(1.0f, 0.8f, 0.15f);
        drawText(140.0f, WIN_H - 130.0f, buf, GLUT_BITMAP_TIMES_ROMAN_24);
    }
    if (p2.comboHitCount >= 2 && p2.comboDisplayTimer > 0)
    {
        sprintf(buf, "%d HIT COMBO!", p2.comboHitCount);
        glColor3f(1.0f, 0.5f, 0.6f);
        drawText(WIN_W - 340.0f, WIN_H - 130.0f, buf, GLUT_BITMAP_TIMES_ROMAN_24);
    }

    /* FPS & ping dummy (pojok kanan atas kecil) */
    sprintf(buf, "FPS:%.0f  PING:%dms", fpsDisplay, 18 + (gFrameCount % 7));
    glColor3f(0.5f, 0.5f, 0.55f);
    drawText(WIN_W - 190.0f, WIN_H - 96.0f, buf, GLUT_BITMAP_HELVETICA_10);

    /* coin & level kecil pojok kiri bawah HUD atas */
    sprintf(buf, "COIN:%ld  LV:%d", accCoins, accLevel);
    glColor3f(1.0f, 0.85f, 0.3f);
    drawText(20.0f, WIN_H - 96.0f, buf, GLUT_BITMAP_HELVETICA_10);

    if (isTrainingMode)
    {
        glColor3f(0.4f, 1.0f, 0.6f);
        drawText(WIN_W/2.0f - 60.0f, WIN_H - 96.0f, "TRAINING MODE", GLUT_BITMAP_HELVETICA_10);
        sprintf(buf, "HP:%s EN:%s AI:%s", trainInfHP?"INF":"OFF",
                trainInfEnergy?"INF":"OFF", trainAIOff?"OFF":"ON");
        drawText(WIN_W/2.0f - 90.0f, WIN_H - 108.0f, buf, GLUT_BITMAP_HELVETICA_10);
    }

    /* hitbox debug overlay */
    if (showHitboxDebug || (isTrainingMode && trainHitboxOn))
    {
        glColor3f(0.2f, 1.0f, 0.2f);
        glLineWidth(2.0f);
        glBegin(GL_LINE_LOOP); /* hurtbox p1 */
            glVertex2f(p1.x - p1.width/2 - camX, p1.y - camX*0);
            glVertex2f(p1.x + p1.width/2 - camX, p1.y - camX*0);
            glVertex2f(p1.x + p1.width/2 - camX, p1.y + p1.height - camX*0);
            glVertex2f(p1.x - p1.width/2 - camX, p1.y + p1.height - camX*0);
        glEnd();
    }

    drawToasts();
}

void drawRoundBanner()
{
    char buf[32];
    glColor3f(1.0f, 1.0f, 1.0f);

    if (roundPhase == RP_READY)
    {
        sprintf(buf, "ROUND %d", currentRound);
        drawText(WIN_W/2.0f - textWidth(buf, GLUT_BITMAP_TIMES_ROMAN_24)/2.0f, WIN_H/2.0f + 30.0f, buf, GLUT_BITMAP_TIMES_ROMAN_24);
        glColor3f(1.0f, 0.85f, 0.2f);
        drawText(WIN_W/2.0f - 34.0f, WIN_H/2.0f - 10.0f, "READY", GLUT_BITMAP_TIMES_ROMAN_24);
    }
    else if (roundPhase == RP_FIGHT)
    {
        glColor3f(1.0f, 0.25f, 0.2f);
        drawText(WIN_W/2.0f - 34.0f, WIN_H/2.0f, "FIGHT!", GLUT_BITMAP_TIMES_ROMAN_24);
    }
    else if (roundPhase == RP_KO)
    {
        glColor3f(1.0f, 0.2f, 0.15f);
        drawText(WIN_W/2.0f - 24.0f, WIN_H/2.0f + 40.0f, "K.O.", GLUT_BITMAP_TIMES_ROMAN_24);
    }
    else if (roundPhase == RP_ROUNDEND)
    {
        const char *who = (winnerId == 1) ? p1.name : p2.name;
        sprintf(buf, "%s WINS!", who);
        glColor3f(1.0f, 1.0f, 0.3f);
        drawText(WIN_W/2.0f - textWidth(buf, GLUT_BITMAP_TIMES_ROMAN_24)/2.0f, WIN_H/2.0f + 40.0f, buf, GLUT_BITMAP_TIMES_ROMAN_24);

        bool isFinal = (currentRound >= 3) || p1.roundWins >= 2 || p2.roundWins >= 2;
        glColor3f(0.85f, 0.85f, 0.9f);
        const char *nxt = isFinal ? "FINAL ROUND OVER" : (currentRound == 2 ? "FINAL ROUND" : "NEXT ROUND");
        drawText(WIN_W/2.0f - textWidth(nxt, GLUT_BITMAP_HELVETICA_18)/2.0f, WIN_H/2.0f, nxt, GLUT_BITMAP_HELVETICA_18);
    }
}

/* =======================================================================
   =============================   M E N U   ================================
   ======================================================================= */
void drawMainMenu()
{
    glColor3f(0.03f, 0.03f, 0.08f);
    drawRect(WIN_W/2.0f, WIN_H/2.0f, WIN_W, WIN_H);

    glColor3f(1.0f, 0.85f, 0.2f);
    drawText(WIN_W/2.0f - 220.0f, WIN_H - 140.0f, "F R E E G L U T   F I G H T E R", GLUT_BITMAP_TIMES_ROMAN_24);

    char coinBuf[32];
    sprintf(coinBuf, "COIN: %ld   LV %d", accCoins, accLevel);
    glColor3f(1.0f, 0.9f, 0.4f);
    drawText(WIN_W/2.0f - textWidth(coinBuf, GLUT_BITMAP_HELVETICA_18)/2.0f, WIN_H - 170.0f, coinBuf, GLUT_BITMAP_HELVETICA_18);

    int i;
    for (i = 0; i < MENU_COUNT; i++)
    {
        float yy = WIN_H/2.0f + 60.0f - i * 46.0f;
        if (i == menuIndex)
        {
            glColor3f(1.0f, 0.3f, 0.2f);
            drawText(WIN_W/2.0f - 140.0f, yy, ">>", GLUT_BITMAP_TIMES_ROMAN_24);
            glColor3f(1.0f, 1.0f, 1.0f);
        }
        else
        {
            glColor3f(0.6f, 0.6f, 0.65f);
        }
        drawText(WIN_W/2.0f - 90.0f, yy, menuItems[i], GLUT_BITMAP_TIMES_ROMAN_24);
    }

    glColor3f(0.45f, 0.45f, 0.5f);
    drawText(WIN_W/2.0f - 150.0f, 60.0f, "W/S pilih  -  ENTER konfirmasi  -  ESC keluar", GLUT_BITMAP_HELVETICA_18);
}

void drawDifficultyMenu()
{
    glColor3f(0.03f, 0.03f, 0.08f);
    drawRect(WIN_W/2.0f, WIN_H/2.0f, WIN_W, WIN_H);
    glColor3f(1.0f,1.0f,1.0f);
    drawText(WIN_W/2.0f - 90.0f, WIN_H/2.0f + 100.0f, "DIFFICULTY", GLUT_BITMAP_TIMES_ROMAN_24);

    const char *names[3] = {"EASY", "NORMAL", "HARD"};
    int i;
    for (i = 0; i < 3; i++)
    {
        if (i + 1 == diffIndex) glColor3f(1.0f, 0.3f, 0.2f); else glColor3f(0.6f,0.6f,0.65f);
        drawText(WIN_W/2.0f - 50.0f, WIN_H/2.0f + 30.0f - i * 40.0f, names[i], GLUT_BITMAP_TIMES_ROMAN_24);
    }
    glColor3f(0.45f, 0.45f, 0.5f);
    drawText(WIN_W/2.0f - 190.0f, 60.0f, "W/S pilih  -  ENTER simpan  -  ESC kembali", GLUT_BITMAP_HELVETICA_18);
}

void drawControlsScreen()
{
    glColor3f(0.03f, 0.03f, 0.08f);
    drawRect(WIN_W/2.0f, WIN_H/2.0f, WIN_W, WIN_H);
    glColor3f(1.0f,1.0f,1.0f);
    drawText(WIN_W/2.0f - 70.0f, WIN_H - 120.0f, "CONTROLS", GLUT_BITMAP_TIMES_ROMAN_24);

    const char *lines[15] = {
        "A / D       : Gerak kiri / kanan",
        "W           : Lompat (tekan lagi di udara = double jump)",
        "S (tahan)   : Block / Crouch / Fast Fall (di udara)",
        "J           : Punch Ringan",
        "U           : Punch Berat",
        "K           : Kick Ringan",
        "I           : Kick Berat",
        "L           : Super (energy penuh)",
        "SPACE       : Dash (darat) / Air Dash (udara, 1x)",
        "DD / AA     : Forward / Back Dash",
        "SPACE saat attack ringan : Dash Cancel",
        "F           : Interaksi / Training Reset",
        "F1          : Toggle Hitbox Debug",
        "S,D,J / S,A,K / A,A,D,J  : Special Move",
        "ESC di menu utama : Keluar"
    };
    int i;
    for (i = 0; i < 15; i++)
    {
        glColor3f(0.8f, 0.8f, 0.85f);
        drawText(WIN_W/2.0f - 280.0f, WIN_H - 170.0f - i * 28.0f, lines[i], GLUT_BITMAP_HELVETICA_18);
    }
    glColor3f(0.45f, 0.45f, 0.5f);
    drawText(WIN_W/2.0f - 90.0f, 50.0f, "ESC untuk kembali", GLUT_BITMAP_HELVETICA_18);
}

void drawCreditsScreen()
{
    glColor3f(0.03f, 0.03f, 0.08f);
    drawRect(WIN_W/2.0f, WIN_H/2.0f, WIN_W, WIN_H);
    glColor3f(1.0f,1.0f,1.0f);
    drawText(WIN_W/2.0f - 60.0f, WIN_H/2.0f + 60.0f, "CREDITS", GLUT_BITMAP_TIMES_ROMAN_24);
    glColor3f(0.75f, 0.75f, 0.8f);
    drawText(WIN_W/2.0f - 210.0f, WIN_H/2.0f, "Dibuat dengan FreeGLUT + OpenGL Immediate Mode", GLUT_BITMAP_HELVETICA_18);
    drawText(WIN_W/2.0f - 150.0f, WIN_H/2.0f - 30.0f, "Computer Graphics Practicum Project", GLUT_BITMAP_HELVETICA_18);
    glColor3f(0.45f, 0.45f, 0.5f);
    drawText(WIN_W/2.0f - 90.0f, 50.0f, "ESC untuk kembali", GLUT_BITMAP_HELVETICA_18);
}

void drawPauseMenu()
{
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.0f,0.0f,0.0f,0.65f);
    glBegin(GL_QUADS);
        glVertex2f(0,0); glVertex2f(WIN_W,0); glVertex2f(WIN_W,WIN_H); glVertex2f(0,WIN_H);
    glEnd();
    glDisable(GL_BLEND);

    glColor3f(1.0f,1.0f,0.3f);
    drawText(WIN_W/2.0f - 46.0f, WIN_H/2.0f + 90.0f, "PAUSE", GLUT_BITMAP_TIMES_ROMAN_24);

    int i;
    for (i = 0; i < PAUSE_COUNT; i++)
    {
        if (i == pauseIndex) glColor3f(1.0f, 0.3f, 0.2f); else glColor3f(0.7f,0.7f,0.75f);
        drawText(WIN_W/2.0f - 70.0f, WIN_H/2.0f + 20.0f - i * 40.0f, pauseItems[i], GLUT_BITMAP_TIMES_ROMAN_24);
    }
}

void drawMatchOverScreen()
{
    glColor3f(0.02f, 0.02f, 0.05f);
    drawRect(WIN_W/2.0f, WIN_H/2.0f, WIN_W, WIN_H);

    const char *who = (p1.roundWins > p2.roundWins) ? p1.name : p2.name;
    char buf[32];
    sprintf(buf, "%s WINS THE MATCH!", who);
    glColor3f(1.0f, 0.85f, 0.2f);
    drawText(WIN_W/2.0f - textWidth(buf, GLUT_BITMAP_TIMES_ROMAN_24)/2.0f, WIN_H/2.0f + 20.0f, buf, GLUT_BITMAP_TIMES_ROMAN_24);

    glColor3f(0.7f, 0.7f, 0.75f);
    drawText(WIN_W/2.0f - 150.0f, WIN_H/2.0f - 30.0f, "Tekan R untuk main lagi, ESC untuk menu", GLUT_BITMAP_HELVETICA_18);

    if (!isTrainingMode)
    {
        char rw[48];
        sprintf(rw, "+%ld COIN   +%ld EXP", accCoins, accExp);
        glColor3f(1.0f, 0.9f, 0.3f);
        drawText(WIN_W/2.0f - textWidth(rw, GLUT_BITMAP_HELVETICA_18)/2.0f, WIN_H/2.0f - 70.0f, rw, GLUT_BITMAP_HELVETICA_18);
    }
}

/* --- SHOP: navigasi A/D antar item, ENTER beli/pakai, ESC kembali --- */
void drawShopMenu()
{
    glColor3f(0.02f, 0.02f, 0.06f);
    drawRect(WIN_W/2.0f, WIN_H/2.0f, WIN_W, WIN_H);

    glColor3f(1.0f, 0.85f, 0.2f);
    drawText(WIN_W/2.0f - 50.0f, WIN_H - 90.0f, "SHOP", GLUT_BITMAP_TIMES_ROMAN_24);

    char coinBuf[32];
    sprintf(coinBuf, "COIN: %ld", accCoins);
    glColor3f(1.0f, 0.9f, 0.3f);
    drawText(WIN_W - 200.0f, WIN_H - 90.0f, coinBuf, GLUT_BITMAP_HELVETICA_18);

    SkinDef *sk = &skinDefs[shopIndex];

    /* preview kotak warna besar di tengah, sebagai representasi skin
       (bukan model 3/4 penuh -- lihat catatan scope di header file) */
    glColor3f(sk->r, sk->g, sk->b);
    drawRect(WIN_W/2.0f, WIN_H/2.0f + 40.0f, 90.0f, 150.0f);
    glColor3f(sk->auraR, sk->auraG, sk->auraB);
    drawCircle(WIN_W/2.0f, WIN_H/2.0f + 40.0f, 90.0f + (float)sin(gFrameCount*0.1f)*4.0f, 24);
    glColor3f(sk->r, sk->g, sk->b);
    drawRect(WIN_W/2.0f, WIN_H/2.0f + 40.0f, 90.0f, 150.0f);

    glColor3f(1.0f,1.0f,1.0f);
    drawText(WIN_W/2.0f - textWidth(sk->name, GLUT_BITMAP_TIMES_ROMAN_24)/2.0f, WIN_H/2.0f - 90.0f,
              sk->name, GLUT_BITMAP_TIMES_ROMAN_24);

    char priceBuf[32];
    if (accUnlocked[shopIndex])
        sprintf(priceBuf, (accSelectedSkin == shopIndex) ? "EQUIPPED" : "OWNED - ENTER to equip");
    else
        sprintf(priceBuf, "%d COIN - ENTER to buy", sk->cost);
    glColor3f(0.8f, 0.9f, 1.0f);
    drawText(WIN_W/2.0f - textWidth(priceBuf, GLUT_BITMAP_HELVETICA_18)/2.0f, WIN_H/2.0f - 120.0f,
              priceBuf, GLUT_BITMAP_HELVETICA_18);

    glColor3f(0.5f, 0.5f, 0.55f);
    drawText(WIN_W/2.0f - 30.0f, WIN_H/2.0f - 60.0f, "< A", GLUT_BITMAP_HELVETICA_18);
    drawText(WIN_W/2.0f + 10.0f, WIN_H/2.0f - 60.0f, "D >", GLUT_BITMAP_HELVETICA_18);

    glColor3f(0.45f, 0.45f, 0.5f);
    drawText(WIN_W/2.0f - 210.0f, 50.0f, "A/D pilih skin  -  ENTER beli/pakai  -  ESC kembali", GLUT_BITMAP_HELVETICA_18);
}

/* =======================================================================
   =========================   G A M E   L O G I C   ========================
   ======================================================================= */
void resetPlayerRound(Player *p, float startX, bool faceRight)
{
    int skin = p->skinId;
    float r = p->r, g = p->g, b = p->b;
    int wins = p->roundWins;
    int aiLvl = p->aiLevel;
    char nm[16]; strncpy(nm, p->name, 15); nm[15] = '\0';

    initPlayer(p, startX, faceRight, nm, aiLvl);
    p->skinId = skin;
    p->r = r; p->g = g; p->b = b;
    p->roundWins = wins;
}

void startNewMatch(bool training)
{
    isTrainingMode = training;
    initPlayer(&p1, 340.0f, true,  "KEN", 0);
    applySkin(&p1, accSelectedSkin);
    initPlayer(&p2, 940.0f, false, "DAN", training ? 0 : diffIndex);

    if (training) { trainInfHP = true; trainInfEnergy = true; trainAIOff = true; }

    currentRound = 1;
    p1.roundWins = 0; p2.roundWins = 0;
    winnerId = 0;
    startNewRound();
    gameState = GS_FIGHT;
}

void startNewRound()
{
    resetPlayerRound(&p1, 340.0f, true);
    resetPlayerRound(&p2, 940.0f, false);
    matchTimer = 99;
    matchTimerTick = 0;
    roundPhase = RP_READY;
    roundPhaseTimer = 0;
    winnerId = 0;
    camZoom = 1.0f; camZoomTarget = 1.0f;
    camShakeTimer = 0;
    slowMoTimer = 0;

    int i;
    for (i = 0; i < MAX_PARTICLES; i++) particles[i].active = false;
    for (i = 0; i < MAX_DMGNUM; i++) dmgNumbers[i].active = false;
    for (i = 0; i < MAX_AFTERIMG; i++) afterImages[i].active = false;
}

void addExp(long amount)
{
    accExp += amount;
    while (accExp >= accExpToNext)
    {
        accExp -= accExpToNext;
        accLevel++;
        accExpToNext = 500 + (long)accLevel * 120;
        char buf[48];
        sprintf(buf, "LEVEL UP! Now Lv.%d", accLevel);
        pushToast(buf);
    }
}

void checkAchievements(int comboMax, bool perfect)
{
    if (!achFirstWin) { achFirstWin = true; pushToast("Achievement: First Win"); }
    if (!achCombo10 && comboMax >= 10) { achCombo10 = true; pushToast("Achievement: 100 Combo Path Started"); }
    if (!achComboMaster && comboMax >= 15) { achComboMaster = true; pushToast("Achievement: Combo Master"); }
    if (!achPerfect && perfect) { achPerfect = true; pushToast("Achievement: Perfect Match"); }
    if (!achChampion && p1.roundWins >= 2) { achChampion = true; pushToast("Achievement: Champion"); }
}

void awardMatchRewards(bool won, int comboMax, bool perfect)
{
    if (isTrainingMode) return;

    long coinGain = 0;
    if (won) coinGain += 250;
    if (comboMax >= 4) coinGain += 25;
    if (perfect) coinGain += 100;

    accCoins += coinGain;
    addExp(won ? 100 : 40);

    if (won) checkAchievements(comboMax, perfect);

    char buf[48];
    sprintf(buf, "+%ld COIN", coinGain);
    pushToast(buf);

    saveGame();
}

void checkMatchWinner()
{
    if (p1.roundWins >= 2 || p2.roundWins >= 2)
    {
        bool p1Won = p1.roundWins >= 2;
        bool perfect = p1Won && p1.tookNoDamage;
        int comboMax = p1.comboHitCount > p2.comboHitCount ? p1.comboHitCount : p2.comboHitCount;
        awardMatchRewards(p1Won, comboMax, perfect);
        gameState = GS_MATCHOVER;
    }
    else
    {
        currentRound++;
        startNewRound();
    }
}

void updateRoundSystem()
{
    roundPhaseTimer++;

    switch (roundPhase)
    {
    case RP_READY:
        if (roundPhaseTimer > 70) { roundPhase = RP_FIGHT; roundPhaseTimer = 0; }
        break;

    case RP_FIGHT:
        if (roundPhaseTimer > 40) { roundPhase = RP_FIGHTING; roundPhaseTimer = 0; }
        break;

    case RP_FIGHTING:
        matchTimerTick++;
        if (matchTimerTick >= 60)
        {
            matchTimerTick = 0;
            if (matchTimer > 0) matchTimer--;
            if (matchTimer <= 0)
            {
                if (p1.health > p2.health)      winnerId = 1;
                else if (p2.health > p1.health) winnerId = 2;
                else                              winnerId = 0;

                if (winnerId == 1) { p1.state = ST_WIN; p2.state = ST_LOSE; }
                else if (winnerId == 2) { p2.state = ST_WIN; p1.state = ST_LOSE; }

                roundPhase = RP_ROUNDEND;
                roundPhaseTimer = 0;
                if (winnerId == 1) p1.roundWins++;
                else if (winnerId == 2) p2.roundWins++;
            }
        }
        break;

    case RP_KO:
        if (roundPhaseTimer > DUR_KO)
        {
            if (winnerId == 1) p1.roundWins++;
            else if (winnerId == 2) p2.roundWins++;
            roundPhase = RP_ROUNDEND;
            roundPhaseTimer = 0;
        }
        break;

    case RP_ROUNDEND:
        if (roundPhaseTimer > 110)
        {
            if (!isTrainingMode) checkMatchWinner();
            else { roundPhase = RP_READY; roundPhaseTimer = 0; startNewRound(); }
        }
        break;

    default: break;
    }
}

/* =======================================================================
   =========================   S A V E   /   L O A D   =======================
   Format biner sederhana: header 4 byte "FGS1" lalu field tetap. Kalau
   file tidak ada / rusak, jatuh kembali ke default (skin default terbuka,
   coin 0) supaya game tetap jalan dari awal.
   ======================================================================= */
void saveGame()
{
    FILE *f = fopen("save.dat", "wb");
    if (!f) return;
    const char magic[4] = { 'F','G','S','1' };
    fwrite(magic, sizeof(char), 4, f);
    fwrite(&accCoins, sizeof(long), 1, f);
    fwrite(&accLevel, sizeof(int), 1, f);
    fwrite(&accExp, sizeof(long), 1, f);
    fwrite(&accExpToNext, sizeof(long), 1, f);
    fwrite(&accSelectedSkin, sizeof(int), 1, f);
    fwrite(accUnlocked, sizeof(bool), NUM_SKINS, f);
    fwrite(&diffIndex, sizeof(int), 1, f);
    fwrite(&achFirstWin, sizeof(bool), 1, f);
    fwrite(&achCombo10, sizeof(bool), 1, f);
    fwrite(&achPerfect, sizeof(bool), 1, f);
    fwrite(&achComboMaster, sizeof(bool), 1, f);
    fwrite(&achChampion, sizeof(bool), 1, f);
    fclose(f);
}

void loadGame()
{
    int i;
    for (i = 0; i < NUM_SKINS; i++) accUnlocked[i] = (i == 0); /* default: hanya skin 0 terbuka */

    FILE *f = fopen("save.dat", "rb");
    if (!f) return;

    char magic[4];
    if (fread(magic, sizeof(char), 4, f) != 4 ||
        magic[0]!='F' || magic[1]!='G' || magic[2]!='S' || magic[3]!='1')
    {
        fclose(f);
        return; /* file bukan format kita / korup -> pakai default */
    }

    fread(&accCoins, sizeof(long), 1, f);
    fread(&accLevel, sizeof(int), 1, f);
    fread(&accExp, sizeof(long), 1, f);
    fread(&accExpToNext, sizeof(long), 1, f);
    fread(&accSelectedSkin, sizeof(int), 1, f);
    fread(accUnlocked, sizeof(bool), NUM_SKINS, f);
    fread(&diffIndex, sizeof(int), 1, f);
    fread(&achFirstWin, sizeof(bool), 1, f);
    fread(&achCombo10, sizeof(bool), 1, f);
    fread(&achPerfect, sizeof(bool), 1, f);
    fread(&achComboMaster, sizeof(bool), 1, f);
    fread(&achChampion, sizeof(bool), 1, f);
    fclose(f);

    if (accSelectedSkin < 0 || accSelectedSkin >= NUM_SKINS) accSelectedSkin = 0;
    accUnlocked[0] = true; /* skin default selalu terbuka */
}

/* =======================================================================
   ==========================   A U D I O   (placeholder)   =================
   Fungsi kosong, disiapkan agar mudah dihubungkan ke library audio nanti.
   ======================================================================= */
void PlayPunch()   { /* TODO: hubungkan sound engine */ }
void PlayKick()    { /* TODO: hubungkan sound engine */ }
void PlayJump()    { /* TODO: hubungkan sound engine */ }
void PlaySpecial() { /* TODO: hubungkan sound engine */ }
void PlaySuper()   { /* TODO: hubungkan sound engine */ }
void PlayBlock()   { /* TODO: hubungkan sound engine */ }
void PlayWin()     { /* TODO: hubungkan sound engine */ }
void PlayMenuSound()  { /* TODO: hubungkan sound engine */ }
void PlayCoinSound()  { /* TODO: hubungkan sound engine */ }
void PlayUnlockSound(){ /* TODO: hubungkan sound engine */ }
void PlayComboSound() { /* TODO: hubungkan sound engine */ }
void PlayLoseSound()  { /* TODO: hubungkan sound engine */ }

/* =======================================================================
   =========================   R E N D E R I N G   ==========================
   ======================================================================= */
void display()
{
    glClear(GL_COLOR_BUFFER_BIT);
    glLoadIdentity();

    if (gameState == GS_MENU)          { drawMainMenu(); glutSwapBuffers(); return; }
    if (gameState == GS_DIFFICULTY)    { drawDifficultyMenu(); glutSwapBuffers(); return; }
    if (gameState == GS_CONTROLS)      { drawControlsScreen(); glutSwapBuffers(); return; }
    if (gameState == GS_CREDITS)       { drawCreditsScreen(); glutSwapBuffers(); return; }
    if (gameState == GS_SHOP)          { drawShopMenu(); glutSwapBuffers(); return; }
    if (gameState == GS_MATCHOVER)     { drawMatchOverScreen(); glutSwapBuffers(); return; }

    /* ---- dunia permainan (terkena kamera: zoom, pan, shake) ---- */
    glPushMatrix();
        glTranslatef(WIN_W/2.0f, WIN_H/2.0f, 0.0f);
        glScalef(camZoom, camZoom, 1.0f);
        glTranslatef(-WIN_W/2.0f - camX * 0.0f, -WIN_H/2.0f, 0.0f);
        glTranslatef(camShakeX, camShakeY, 0.0f);

        drawBackground();
        drawArena();

        drawShadow(&p1);
        drawShadow(&p2);
        drawAfterImages();

        if (p1.y <= p2.y) { drawCharacter(&p1); drawCharacter(&p2); }
        else               { drawCharacter(&p2); drawCharacter(&p1); }

        drawParticles();
        drawDamageNumbers();
    glPopMatrix();

    /* ---- layar (HUD, flash, banner) tidak terkena kamera ---- */
    drawHUD();
    drawRoundBanner();

    if (flashAlpha > 0.01f)
    {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(1.0f, 1.0f, 1.0f, flashAlpha);
        glBegin(GL_QUADS);
            glVertex2f(0,0); glVertex2f(WIN_W,0); glVertex2f(WIN_W,WIN_H); glVertex2f(0,WIN_H);
        glEnd();
        glDisable(GL_BLEND);
    }

    /* tint biru tipis saat slow-motion supaya terasa berbeda dari kondisi normal */
    if (slowMoTimer > 0)
    {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(0.1f, 0.2f, 0.5f, 0.10f);
        glBegin(GL_QUADS);
            glVertex2f(0,0); glVertex2f(WIN_W,0); glVertex2f(WIN_W,WIN_H); glVertex2f(0,WIN_H);
        glEnd();
        glDisable(GL_BLEND);
    }

    if (gameState == GS_PAUSE) drawPauseMenu();

    glutSwapBuffers();
}

void reshape(int w, int h)
{
    if (h == 0) h = 1;
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluOrtho2D(0.0, WIN_W, 0.0, WIN_H);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

/* =======================================================================
   =============================   I N P U T   ==============================
   ======================================================================= */
void keyboard(unsigned char key, int x, int y)
{
    (void)x; (void)y;
    keys[key] = true;

    if (key == 27) /* ESC */
    {
        if (gameState == GS_FIGHT) { gameState = GS_PAUSE; pauseIndex = 0; }
        else if (gameState == GS_PAUSE) { gameState = GS_FIGHT; }
        else if (gameState == GS_DIFFICULTY || gameState == GS_CONTROLS ||
                 gameState == GS_CREDITS || gameState == GS_SHOP)
            gameState = GS_MENU;
        else if (gameState == GS_MATCHOVER) gameState = GS_MENU;
        else if (gameState == GS_MENU) exit(0);
    }

    if (key == 13) /* ENTER */
    {
        if (gameState == GS_MENU)
        {
            switch (menuIndex)
            {
            case 0: startNewMatch(false); break;                 /* Start Game */
            case 1: startNewMatch(true);  break;                 /* Training   */
            case 2: startNewMatch(false); break;                 /* Versus AI  */
            case 3: gameState = GS_DIFFICULTY; break;             /* Difficulty */
            case 4: gameState = GS_SHOP; shopIndex = accSelectedSkin; break; /* Shop */
            case 5: gameState = GS_CONTROLS; break;                /* Controls   */
            case 6: gameState = GS_CREDITS; break;                 /* Credits    */
            }
        }
        else if (gameState == GS_DIFFICULTY) { gameState = GS_MENU; }
        else if (gameState == GS_SHOP)
        {
            if (accUnlocked[shopIndex])
            {
                accSelectedSkin = shopIndex;
                saveGame();
            }
            else if (accCoins >= skinDefs[shopIndex].cost)
            {
                accCoins -= skinDefs[shopIndex].cost;
                accUnlocked[shopIndex] = true;
                accSelectedSkin = shopIndex;
                PlayUnlockSound();
                pushToast("Skin Unlocked!");
                saveGame();
            }
        }
        else if (gameState == GS_PAUSE)
        {
            switch (pauseIndex)
            {
            case 0: gameState = GS_FIGHT; break;                    /* Resume */
            case 1: startNewMatch(isTrainingMode); break;            /* Restart */
            case 2: gameState = GS_MENU; break;                       /* Quit    */
            }
        }
    }

    if ((key == 'w' || key == 'W'))
    {
        if (gameState == GS_MENU) { menuIndex = (menuIndex - 1 + MENU_COUNT) % MENU_COUNT; }
        else if (gameState == GS_DIFFICULTY) { diffIndex = (diffIndex < 3) ? diffIndex + 1 : 3; }
        else if (gameState == GS_PAUSE) { pauseIndex = (pauseIndex - 1 + PAUSE_COUNT) % PAUSE_COUNT; }
    }
    if ((key == 's' || key == 'S'))
    {
        if (gameState == GS_MENU) { menuIndex = (menuIndex + 1) % MENU_COUNT; }
        else if (gameState == GS_DIFFICULTY) { diffIndex = (diffIndex > 1) ? diffIndex - 1 : 1; }
        else if (gameState == GS_PAUSE) { pauseIndex = (pauseIndex + 1) % PAUSE_COUNT; }
    }
    if ((key == 'a' || key == 'A'))
    {
        if (gameState == GS_SHOP) shopIndex = (shopIndex - 1 + NUM_SKINS) % NUM_SKINS;
    }
    if ((key == 'd' || key == 'D'))
    {
        if (gameState == GS_SHOP) shopIndex = (shopIndex + 1) % NUM_SKINS;
    }

    if (key == 'r' || key == 'R')
    {
        if (gameState == GS_MATCHOVER) startNewMatch(isTrainingMode);
    }

    /* training toggle (angka 1-4) */
    if (gameState == GS_FIGHT && isTrainingMode)
    {
        if (key == '1') trainInfHP = !trainInfHP;
        if (key == '2') trainInfEnergy = !trainInfEnergy;
        if (key == '3') trainHitboxOn = !trainHitboxOn;
        if (key == '4') trainAIOff = !trainAIOff;
    }
}

void keyboardUp(unsigned char key, int x, int y)
{
    (void)x; (void)y;
    keys[key] = false;
}

void specialKeyDown(int key, int x, int y)
{
    (void)x; (void)y;
    if (key == GLUT_KEY_F1)
    {
        showHitboxDebug = !showHitboxDebug;
    }
}

/* =======================================================================
   ===============================   M A I N   L O O P   =====================
   ======================================================================= */
void update(int value)
{
    (void)value;
    gFrameCount++;

    fpsFrameAccum++;
    fpsTimeAccum += 16;
    if (fpsTimeAccum >= 500)
    {
        fpsDisplay = (float)fpsFrameAccum * 1000.0f / (float)fpsTimeAccum;
        fpsFrameAccum = 0;
        fpsTimeAccum = 0;
    }

    updateToasts();

    if (gameState == GS_FIGHT)
    {
        /* slow-motion: langkahi update fisik pada sebagian frame supaya
           terasa melambat tanpa mengubah semua durasi/timer di kode */
        bool skipThisFrame = (timeScale < 1.0f) && (gFrameCount % 3 != 0);

        if (globalHitStop > 0)
        {
            /* hit-stop: dunia membeku sesaat, efek layar tetap jalan */
            globalHitStop--;
        }
        else if (roundPhase == RP_READY || roundPhase == RP_FIGHT)
        {
            /* selama banner Ready/Fight, karakter idle tapi animasi tetap jalan */
            updateAnimationPose(&p1);
            updateAnimationPose(&p2);
            p1.frame++; p2.frame++;
        }
        else if (!skipThisFrame)
        {
            handlePlayerInput();
            enemyAI();

            physicsStep(&p1);
            physicsStep(&p2);

            attackSystem(&p1, &p2);
            attackSystem(&p2, &p1);

            if (roundPhase == RP_FIGHTING || roundPhase == RP_KO)
                collisionCheck();

            updateAnimationPose(&p1);
            updateAnimationPose(&p2);
        }

        updateParticles();
        updateDamageNumbers();
        updateAfterImages();
        updateCamera();
        updateRoundSystem();

        int i;
        for (i = 0; i < 256; i++) keysPrev[i] = keys[i];
    }

    glutPostRedisplay();
    glutTimerFunc(16, update, 0);
}

void init()
{
    int i;
    glClearColor(0.02f, 0.02f, 0.05f, 1.0f);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluOrtho2D(0.0, WIN_W, 0.0, WIN_H);
    glMatrixMode(GL_MODELVIEW);

    for (i = 0; i < 256; i++) { keys[i] = false; keysPrev[i] = false; }
    for (i = 0; i < MAX_PARTICLES; i++) particles[i].active = false;
    for (i = 0; i < MAX_DMGNUM; i++) dmgNumbers[i].active = false;
    for (i = 0; i < MAX_AFTERIMG; i++) afterImages[i].active = false;
    for (i = 0; i < MAX_TOAST; i++) toasts[i].active = false;

    srand((unsigned int)time(NULL));

    loadGame();

    initPlayer(&p1, 340.0f, true,  "KEN", 0);
    applySkin(&p1, accSelectedSkin);
    initPlayer(&p2, 940.0f, false, "DAN", diffIndex);

    gameState = GS_MENU;
}

int main(int argc, char **argv)
{
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB);
    glutInitWindowSize(WIN_W, WIN_H);
    glutInitWindowPosition(80, 40);
    glutCreateWindow("FREEGLUT MODERN FIGHTING GAME");

    init();

    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard);
    glutKeyboardUpFunc(keyboardUp);
    glutSpecialFunc(specialKeyDown);
    glutTimerFunc(16, update, 0);

    glutMainLoop();
    return 0;
}
