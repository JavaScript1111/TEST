typedef struct Player Player;
typedef struct Enemy Enemy;
typedef struct Punch Punch;
typedef struct Gift Gift;
typedef struct FighterSpritePair FighterSpritePair;
typedef struct ScrollTrack ScrollTrack;

/* Zero pre-hit delay; retained so online punch timing stays in sync. */
#define PUNCH_WINDUP 0.0
#define WHEEL_SPIN_DURATION 3.4
#define ASTRA_PARRY_SPEED_K 0.90

/* Shared universal death animation.  Every death in the game - the local
 * player, the ordinary Solo enemy, the Grounds boss and both sides of an
 * online match - runs through this one pre-result state. */
#define DEATH_PHASE_NONE 0
#define DEATH_PHASE_APPROACH 1
#define DEATH_PHASE_STRIKE 2
#define DEATH_PHASE_COLLAPSE 3
#define DEATH_PHASE_RECOVER 4
#define DEATH_PHASE_DONE 5
#define DEATH_PHASE_ZOMBIE_FADE_OUT 6
#define DEATH_PHASE_ZOMBIE_FADE_IN 7

/* The fighter that is dying. */
#define DEATH_ACTOR_NONE 0
#define DEATH_ACTOR_PLAYER 1
#define DEATH_ACTOR_ENEMY 2
#define DEATH_ACTOR_BOSS 3
#define DEATH_ACTOR_REMOTE 4

/* What the local player is in the sequence. */
#define DEATH_ROLE_NONE 0
#define DEATH_ROLE_KILLER 1
#define DEATH_ROLE_VICTIM 2

/* Who lands the finishing strike. */
#define DEATH_KILLER_NONE 0
#define DEATH_KILLER_LOCAL 1
#define DEATH_KILLER_ENEMY 2
#define DEATH_KILLER_REMOTE 3

struct ScrollTrack {
    double hist_d[4];
    double hist_dt[4];
    int hist_n;
    double frame_d;
    int frame_moved;
};

/* Paired idle and attack texture names for a fighter appearance. */
struct FighterSpritePair {
    const char *idle;
    const char *punch;
};

struct Player {
    double x;
    double y;
    double size;
    double angle;
    double hp;
    double max_hp;
};
struct Enemy {
    double x;
    double y;
    double size;
    double hp;
    double max_hp;
    double angle;
    double state;
    double state_time;
    double cooldown;
    double hit;
    double strafe;
    double dodge_cd;
    double think;
    double px;
    double py;
    double pvx;
    double pvy;
    double seen;
    double flank;
    double mvx;
    double mvy;
    double svx;
    double svy;
    double freeze;
    double freeze_slow;
    double poison;
    double poison_tick;
    double poison_damage;
    double stun;
    double react;
    double speed_var;
    double aim_err;
    /* Stateful Solo tactics.  These fields remember a decision long enough for
     * the bot to act coherently instead of rerolling a direction every frame. */
    double plan;
    double plan_time;
    double attack_pressure;
    double player_attack_seen;
    double player_attack_age;
    double attack_clock, attack_interval, attack_samples, attack_prediction_used;
    double dodge_x;
    double dodge_y;
};
struct Punch {
    double x;
    double y;
    double dx;
    double dy;
    double active;
    double shot;
    double hit;
};
struct Gift {
    double x;
    double y;
    double x0;
    double y0;
    double dx;
    double dy;
    double active;
    double t;
    double shot;
    double pierce;
};
