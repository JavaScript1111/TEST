/* gift sticker inventory, shop purchases, sales, transfers, and admin grants.
 * status: 0 idle, 1 running, 2 done, 3 error, 4 missing user, 5 low cups,
 * 6 none owned, 7 invalid target, 8 collection full (999). */

#define GIFT_N NET_GIFT_TYPE_COUNT

static volatile int s_gift_status = 0;
static char s_gift_recipient[24];
static int s_gift_id = 0, s_gift_grant = 0;
/* cached sticker counts retained across refreshes. */
static volatile int s_gift_counts[GIFT_N] = {0, 0, 0, 0, 0, 0};
/* account nick owning the cached sticker counts. */
static char s_gift_nick[24];
/* generation counter used to discard stale refresh replies. */
static volatile int s_gift_gen = 0;
static volatile int s_gift_load_gen = -1;
static volatile int s_gift_cups = -1;
/* cached per-type gift values from users/<nick>/giftvals (0 = base price).
 * roulette spins move this value; shop price and sell refund follow it. */
static volatile int s_gift_vals[GIFT_N] = {0, 0, 0, 0, 0, 0};
/* last roulette outcome (-1 = none), consumed by the ui. */
static volatile int s_gift_spin_tier = -1;
static volatile int s_gift_spin_value = 0;

static const char *gift_id(double gift) {
    static const char *ids[GIFT_N] = {"poop", "cake", "bear", "rocket", "emerald", "skull"};
    int i = (int)gift;
    return i >= 0 && i < GIFT_N ? ids[i] : "";
}

static int gift_price(int i) {
    static const int prices[GIFT_N] = {25, 100, 250, 400, 500, 6666};
    return i >= 0 && i < GIFT_N ? prices[i] : 0;
}

/* current value of a sticker type: the roulette-upgraded server value when
 * known, otherwise the base shop price. */
static int gift_value_for(int i) {
    int v;
    if (i < 0 || i >= GIFT_N)
        return 0;
    v = s_gift_vals[i];
    return v > 0 ? v : gift_price(i);
}

/* a sold sticker returns 85% of its current value (a 15% fee). */
static int gift_refund_for_value(int value) { return value * 85 / 100; }
static int gift_refund_for(int i) { return gift_refund_for_value(gift_value_for(i)); }

/* roulette tiers: 0 black (gift lost), 1 dark gray (-50%), 2 gray (-15%),
 * 3 red (+25%), 4 green (+60%), 5 violet (maximum upgrade, x2.5).
 * weights out of 100: 5/15/25/25/20/10. */
static int gift_spin_tier_for(int roll) {
    if (roll < 0)
        roll = 0;
    if (roll > 99)
        roll = 99;
    if (roll < 5)
        return 0;
    if (roll < 20)
        return 1;
    if (roll < 45)
        return 2;
    if (roll < 70)
        return 3;
    if (roll < 90)
        return 4;
    return 5;
}

static int gift_spin_value_for(int tier, int value) {
    long long v = value;
    if (tier == 1)
        v = v / 2;
    else if (tier == 2)
        v = v * 85 / 100;
    else if (tier == 3)
        v = v * 125 / 100;
    else if (tier == 4)
        v = v * 160 / 100;
    else if (tier == 5)
        v = v * 250 / 100;
    else
        return value;
    if (v > 999999)
        v = 999999;
    if (v < 1)
        v = 1;
    return (int)v;
}

static int gift_nick_ok(const char *nick) {
    size_t i, n;
    if (!nick || !(n = strlen(nick)) || n > 16)
        return 0;
    for (i = 0; i < n; i++) {
        char c = nick[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
            return 0;
    }
    return 1;
}

static int gift_nick_same(const char *a, const char *b) {
    size_t i;
    if (!a || !b)
        return 0;
    for (i = 0; a[i] && b[i]; i++) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z')
            x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z')
            y = (char)(y - 'A' + 'a');
        if (x != y)
            return 0;
    }
    return a[i] == 0 && b[i] == 0;
}

/* admins purchase stickers without spending cups. */
static int gift_nick_is_admin(const char *nick) {
    return gift_nick_same(nick, "Dimasi4ek229") == 1;
}

/* only catalogued sticker ids can be sent, bought, sold or granted. */
static int gift_action_allowed(int id, const char *nick, int mode) {
    (void)nick;
    (void)mode;
    return id >= 0 && id < GIFT_N;
}

/* fetch sticker counters from users/<nick>/gifts.json. */
static int gift_get_counts(const char *nick, int out[GIFT_N]) {
    char url[URL], resp[2048];
    int i;
    for (i = 0; i < GIFT_N; i++)
        out[i] = 0;
    snprintf(url, sizeof(url), "%s/users/%s/gifts.json", net.base, nick);
    if (fb_http("GET", url, NULL, resp, sizeof(resp)) != 200)
        return 0;
    for (i = 0; i < GIFT_N; i++)
        out[i] = num_int(resp, gift_id(i), 0);
    for (i = 0; i < GIFT_N; i++) {
        if (out[i] < 0)
            out[i] = 0;
        if (out[i] > 999)
            out[i] = 999;
    }
    return 1;
}

/* read per-type gift values from users/<nick>/giftvals.json; missing or
 * unreadable values fall back to the base shop price. */
static void gift_get_vals(const char *nick, int out[GIFT_N]) {
    char url[URL], resp[2048];
    int i;
    for (i = 0; i < GIFT_N; i++)
        out[i] = gift_price(i);
    snprintf(url, sizeof(url), "%s/users/%s/giftvals.json", net.base, nick);
    if (fb_http("GET", url, NULL, resp, sizeof(resp)) != 200)
        return;
    for (i = 0; i < GIFT_N; i++) {
        int v = num_int(resp, gift_id(i), 0);
        if (v > 0)
            out[i] = v > 999999 ? 999999 : v;
    }
}

/* write one sticker counter without touching sibling keys. */
static int gift_put_one(const char *nick, int id, int value) {
    char url[URL], body[32];
    snprintf(url, sizeof(url), "%s/users/%s/gifts/%s.json", net.base, nick, gift_id(id));
    snprintf(body, sizeof(body), "%d", value);
    return fb_http("PUT", url, body, NULL, 0);
}

static int gift_recipient_exists(const char *nick) {
    char url[URL], resp[1024];
    snprintf(url, sizeof(url), "%s/users/%s.json", net.base, nick);
    if (fb_http("GET", url, NULL, resp, sizeof(resp)) != 200)
        return 0;
    return resp[0] == '{';
}

/* build patch payload updating one slash-delimited gift path and optional cup balance. */
static void gift_body(char *body, size_t cap, int cups, int id, int count) {
    if (cups < 0)
        snprintf(body, cap, "{\"gifts/%s\":%d}", gift_id(id), count);
    else
        snprintf(body, cap, "{\"cups\":%d,\"gifts/%s\":%d}", cups, gift_id(id), count);
    net_seal_body(body, cap);
}

static int gift_buy(const char *nick, int id) {
    char url[URL], body[BODY], resp[1024];
    int counts[GIFT_N], vals[GIFT_N], cups, code, price;
    int free_buy = gift_nick_is_admin(nick);
    snprintf(url, sizeof(url), "%s/users/%s/cups.json", net.base, nick);
    if (fb_http("GET", url, NULL, resp, sizeof(resp)) != 200)
        return 3;
    cups = num_int(resp, "", 0);
    gift_get_vals(nick, vals);
    price = vals[id];
    if (free_buy == 0 && cups < price)
        return 5;
    if (!gift_get_counts(nick, counts))
        return 3;
    if (counts[id] >= 999)
        return 8;
    counts[id]++;
    snprintf(url, sizeof(url), "%s/users/%s.json", net.base, nick);
    gift_body(body, sizeof(body), free_buy == 1 ? -1 : cups - price, id, counts[id]);
    code = fb_http("PATCH", url, body, NULL, 0);
    if (code != 200) {
        if (net_log_ok())
            LOGERR("gift buy for '%s': HTTP %d", nick, code);
        return 3;
    }
    /* record resulting server cup balance for shop ui sync. */
    s_gift_cups = free_buy == 1 ? cups : cups - price;
    return 2;
}

static int gift_sell(const char *nick, int id) {
    char url[URL], body[BODY], resp[1024];
    int counts[GIFT_N], vals[GIFT_N], cups, code, refund;
    snprintf(url, sizeof(url), "%s/users/%s/cups.json", net.base, nick);
    if (fb_http("GET", url, NULL, resp, sizeof(resp)) != 200)
        return 3;
    cups = num_int(resp, "", 0);
    if (!gift_get_counts(nick, counts))
        return 3;
    if (counts[id] < 1)
        return 6;
    gift_get_vals(nick, vals);
    refund = gift_refund_for_value(vals[id]);
    counts[id]--;
    snprintf(url, sizeof(url), "%s/users/%s.json", net.base, nick);
    gift_body(body, sizeof(body), cups + refund, id, counts[id]);
    code = fb_http("PATCH", url, body, NULL, 0);
    if (code != 200) {
        if (net_log_ok())
            LOGERR("gift sell for '%s': HTTP %d", nick, code);
        return 3;
    }
    s_gift_cups = cups + refund;
    return 2;
}

static int gift_send(const char *sender, const char *recipient, int id) {
    int mine[GIFT_N], theirs[GIFT_N];
    if (!gift_nick_ok(recipient) || gift_nick_same(sender, recipient))
        return 7;
    if (!gift_recipient_exists(recipient))
        return 4;
    if (!gift_get_counts(sender, mine))
        return 3;
    if (mine[id] < 1)
        return 6;
    if (!gift_get_counts(recipient, theirs))
        return 3;
    if (theirs[id] >= 999)
        return 8;
    mine[id]--;
    if (gift_put_one(sender, id, mine[id]) != 200) {
        if (net_log_ok())
            LOGERR("gift send: cannot take the sticker from '%s'", sender);
        return 3;
    }
    theirs[id]++;
    if (gift_put_one(recipient, id, theirs[id]) != 200) {
        /* restore sender count on failed delivery. */
        mine[id]++;
        gift_put_one(sender, id, mine[id]);
        if (net_log_ok())
            LOGERR("gift send: cannot deliver to '%s'", recipient);
        return 3;
    }
    return 2;
}

static int gift_grant(const char *recipient, int id) {
    int theirs[GIFT_N];
    if (!gift_nick_ok(recipient))
        return 4;
    if (!gift_recipient_exists(recipient))
        return 4;
    if (!gift_get_counts(recipient, theirs))
        return 3;
    if (theirs[id] >= 999)
        return 8;
    theirs[id]++;
    if (gift_put_one(recipient, id, theirs[id]) != 200) {
        if (net_log_ok())
            LOGERR("gift grant for '%s': write failed", recipient);
        return 3;
    }
    return 2;
}

/* roulette spin: stake one owned sticker of this type. the outcome tier is
 * rolled here; black destroys the sticker and resets the type value to the
 * base price when the last one is gone. */
static int gift_spin(const char *nick, int id) {
    char url[URL], body[BODY];
    int counts[GIFT_N], vals[GIFT_N], tier, value, count, code;
    if (!gift_get_counts(nick, counts))
        return 3;
    if (counts[id] < 1)
        return 6;
    gift_get_vals(nick, vals);
    tier = gift_spin_tier_for(rand() % 100);
    value = vals[id];
    count = counts[id];
    if (tier == 0) {
        count--;
        if (count == 0)
            value = gift_price(id);
    } else {
        value = gift_spin_value_for(tier, value);
    }
    snprintf(url, sizeof(url), "%s/users/%s.json", net.base, nick);
    snprintf(body, sizeof(body), "{\"gifts/%s\":%d,\"giftvals/%s\":%d}",
             gift_id(id), count, gift_id(id), value);
    net_seal_body(body, sizeof(body));
    code = fb_http("PATCH", url, body, NULL, 0);
    if (code != 200) {
        if (net_log_ok())
            LOGERR("gift spin for '%s': HTTP %d", nick, code);
        return 3;
    }
    s_gift_spin_tier = tier;
    s_gift_spin_value = value;
    s_gift_vals[id] = value;
    return 2;
}

static void *gift_action_job(void *arg) {
    char nick[24], sender[24], gift[16];
    int id, mode, result = 3;
    (void)arg;
    snprintf(nick, sizeof(nick), "%s", s_gift_recipient);
    lg_lock();
    if (lg.status == NET_LOGIN_OK && lg.local_profile == 1) {
        lg_unlock();
        s_gift_status = 3;
        return NULL;
    }
    snprintf(sender, sizeof(sender), "%s", lg.session_nick);
    lg_unlock();
    id = s_gift_id;
    mode = s_gift_grant;
    snprintf(gift, sizeof(gift), "%s", gift_id(id));
    if (!gift[0] || !sender[0] || !fb_enabled() || !fb_ensure_token())
        goto gift_done;
    if (!gift_action_allowed(id, sender, mode)) {
        result = 7;
        goto gift_done;
    }
    if (mode == 1)
        result = gift_grant(nick, id);
    else if (mode == 2)
        result = gift_buy(sender, id);
    else if (mode == 3)
        result = gift_sell(sender, id);
    else if (mode == 4)
        result = gift_spin(sender, id);
    else
        result = gift_send(sender, nick, id);
gift_done:
    s_gift_status = result;
    return NULL;
}

/* start asynchronous gift action; returns 1 if started, 0 if rejected. */
double net_gift_action(double gift, const char *recipient, double grant) {
    DSThread t;
    int mode = (int)grant;
    /* sticker transfers and purchases are profile writes.  keep the guard at
     * this public api as well as in the account ui so a local nick can never
     * reuse an old authenticated process to alter a server collection. */
    if (net_local_profile_active() == 1)
        return 0;
    if (gift_action_allowed((int)gift, net_login_nick(), mode) == 0)
        return 0;
    if (s_gift_status == 1 || gift < 0 || gift > GIFT_N - 1 || (mode != 1 && mode != 2 && mode != 3 && mode != 0 && mode != 4) || !recipient ||
        strlen(recipient) >= sizeof(s_gift_recipient) || (mode == 0 && !*recipient))
        return 0;
    snprintf(s_gift_recipient, sizeof(s_gift_recipient), "%s", recipient);
    s_gift_id = (int)gift;
    s_gift_grant = mode;
    s_gift_status = 1;
    t = ds_thread_start(gift_action_job, NULL);
    if (t) {
        ds_thread_detach(t);
        return 1;
    }
    s_gift_status = 3;
    return 1;
}

double net_gift_action_status(void) {
    int s = s_gift_status;
    if (s >= 2)
        s_gift_status = 0;
    return (double)s;
}

/* consume updated server cup balance from the last buy/sell (-1 if none). */
double net_gift_cups(void) {
    double v = (double)s_gift_cups;
    s_gift_cups = -1;
    return v;
}


/* return number of sticker types. */
double net_gift_types(void) { return (double)GIFT_N; }

double net_gift_price(double gift) {
    /* the shop price follows the current (possibly upgraded) gift value. */
    return (double)gift_value_for((int)gift);
}

/* consume the last roulette outcome tier/value (-1/0 when none). */
double net_gift_spin_tier(void) {
    int v = s_gift_spin_tier;
    s_gift_spin_tier = -1;
    return (double)v;
}

double net_gift_spin_value(void) {
    int v = s_gift_spin_value;
    s_gift_spin_value = 0;
    return (double)v;
}

double net_gift_refund(double gift) {
    return (double)gift_refund_for((int)gift);
}

static void *gift_counts_job(void *arg) {
    char nick[24], plain[URL], url[FB_URL_MAX], resp[8192];
    int gen = (int)(uintptr_t)arg, ok = 0, n[GIFT_N], vals[GIFT_N], i;
    lg_lock();
    snprintf(nick, sizeof(nick), "%s", lg.session_nick);
    lg_unlock();
    if (nick[0] && fb_enabled() && fb_ensure_token()) {
        snprintf(plain, sizeof(plain), "%s/users/%s/gifts.json", net.base, nick);
        fb_url(url, sizeof(url), plain);
        for (i = 0; i < GIFT_N; i++) {
            n[i] = 0;
            vals[i] = 0;
        }
        if (http("GET", url, NULL, resp, sizeof(resp)) == 200) {
            for (i = 0; i < GIFT_N; i++)
                n[i] = num_int(resp, gift_id(i), 0);
            ok = 1;
            /* per-type values ride along so upgraded prices survive restarts. */
            snprintf(plain, sizeof(plain), "%s/users/%s/giftvals.json", net.base, nick);
            fb_url(url, sizeof(url), plain);
            if (http("GET", url, NULL, resp, sizeof(resp)) == 200) {
                for (i = 0; i < GIFT_N; i++) {
                    int v = num_int(resp, gift_id(i), 0);
                    vals[i] = v > 0 ? (v > 999999 ? 999999 : v) : 0;
                }
            }
        }
    }
    if (gen != s_gift_gen) {
        /* discard reply superseded by a newer local edit. */
        return NULL;
    }
    if (ok) {
        for (i = 0; i < GIFT_N; i++) {
            if (n[i] < 0)
                n[i] = 0;
            if (n[i] > 999)
                n[i] = 999;
            s_gift_counts[i] = n[i];
            s_gift_vals[i] = vals[i];
        }
    }
    return NULL;
}

/* schedule asynchronous refresh of sticker counters. */
void net_gift_refresh(void) {
    char nick[24];
    lg_lock();
    snprintf(nick, sizeof(nick), "%s", lg.session_nick);
    lg_unlock();
    if (strcmp(nick, s_gift_nick) != 0) {
        /* reset cached counts on account switch. */
        memset((void *)s_gift_counts, 0, sizeof(s_gift_counts));
        memset((void *)s_gift_vals, 0, sizeof(s_gift_vals));
        snprintf(s_gift_nick, sizeof(s_gift_nick), "%s", nick);
    }
    s_gift_gen = s_gift_gen + 1;
}

/* update cached count for a single sticker and invalidate in-flight loads. */
void net_gift_count_add(double gift, double delta) {
    int i = (int)gift;
    if (i < 0 || i >= GIFT_N)
        return;
    s_gift_counts[i] = s_gift_counts[i] + (int)delta;
    if (s_gift_counts[i] < 0)
        s_gift_counts[i] = 0;
    if (s_gift_counts[i] > 999)
        s_gift_counts[i] = 999;
    s_gift_gen = s_gift_gen + 1;
}

double net_gift_count(double gift) {
    if (net_local_profile_active() == 1)
        return 0;
    if (s_gift_load_gen != s_gift_gen) {
        DSThread t;
        s_gift_load_gen = s_gift_gen;
        t = ds_thread_start(gift_counts_job, (void *)(uintptr_t)s_gift_gen);
        if (t)
            ds_thread_detach(t);
    }
    int i = (int)gift;
    return i >= 0 && i < GIFT_N ? s_gift_counts[i] : 0;
}
