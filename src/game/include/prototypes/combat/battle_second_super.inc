#define IZUM_BORROW_DASH 0
#define IZUM_BORROW_LIFE 1
#define IZUM_BORROW_SNOW 2
#define IZUM_BORROW_BACK 3
#define IZUM_BORROW_TURRET 4
#define IZUM_BORROW_BALL 5
#define IZUM_BORROW_SHIELD 6
#define IZUM_BORROW_STRIKE 7
#define IZUM_BORROW_OVERCLOCK 8
#define IZUM_BORROW_CANCEL 9
#define IZUM_BORROW_COUNT 10
#define SANTA_BACK_DASH_SCALE (0.78 * 1.10)

/* A second, independent class-super button.  It is 15% smaller than the
 * punch and universal-dash pads, keeping both abilities reachable at once. */
static double battle_super_pad_r(void);
static const char *super_label_for(double cls, double slot);
static void reset_second_super(void);
static void tick_second_super(void);
static double izum_borrowed_shield_active(void);
static void izum_fire_first_ability(void);
static void fire_super2(void);
