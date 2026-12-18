
static uint8_t up_(uint8_t c)
{
    return ((c >= 'a') && (c <= 'z')) ? (uint8_t)(c - 32U) : c;
}

/* does the name hold this word (any case)? */
static bool has_word(const uint8_t *s, int n, const char *w)
{
    const int wl = sm_len(w);
    for (int i = 0; i + wl <= n; ++i)
    {
        int k = 0;
        while ((k < wl) && (up_(s[i + k]) == (uint8_t)w[k]))
        {
            k++;
        }
        if (k == wl)
        {
            return true;
        }
    }
    return false;
}

static bool starts_with(const uint8_t *s, int n, const char *w)
{
    const int wl = sm_len(w);
    if (wl > n)
    {
        return false;
    }
    for (int k = 0; k < wl; ++k)
    {
        if (up_(s[k]) != (uint8_t)w[k])
        {
            return false;
        }
    }
    return true;
}

static bool any_word(const uint8_t *s, int n, const char *const *words, int count)
{
    for (int k = 0; k < count; ++k)
    {
        if (has_word(s, n, words[k]))
        {
            return true;
        }
    }
    return false;
}

#define COUNT_OF(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* A network name only counts when it's the name a gadget makes for itself, so someone's own name for
   their Wi-Fi (like "BigBrother" or "Mercedes' WiFi") never turns into a printer or a car. Each rule
   is a start the maker uses, and what has to follow it:
     T_ANY    nothing more is needed: nobody else starts a name this way
     T_CODE   a mark (space, - or _) if there is one, then 3 or more letters and numbers with at
              least one number in them, like BELL482 or Rogers1A2B
     T_DASH   the same, but the mark has to be there, like BMW_12345
     T_HEX    the mark, then at least 4 numbers or letters A to F, all the way to the end
     T_WHOLE  that's the whole name
     T_CODE2  just two numbers, like NETGEAR42
     T_ID     anything, then a - and at least 6 numbers or letters A to F to finish, like shelly1-ABC123 */
enum { T_ANY = 0, T_CODE, T_DASH, T_HEX, T_WHOLE, T_CODE2, T_ID };
typedef struct
{
    const char *start;
    uint8_t then;
    uint8_t type;
} sm_name_rule_t;

static const sm_name_rule_t s_names[] = {
    /* cameras' and gadgets' own setup networks */
    {"HIKVISION", T_DASH, SM_GAZEBO}, {"DAHUA", T_DASH, SM_GAZEBO}, {"AMCREST", T_DASH, SM_GAZEBO}, {"REOLINK", T_DASH, SM_GAZEBO},
    {"VIVOTEK", T_DASH, SM_GAZEBO}, {"MOBOTIX", T_DASH, SM_GAZEBO}, {"LOREX", T_DASH, SM_GAZEBO}, {"IPCAM", T_DASH, SM_GAZEBO},
    {"GOPRO-BP-", T_ANY, SM_SNAPPER}, {"DJI-", T_ANY, SM_SNAPPER}, {"DJI_", T_ANY, SM_SNAPPER}, {"MAVIC", T_DASH, SM_SNAPPER},
    {"OSMO", T_DASH, SM_SNAPPER},
    {"SHELLY", T_ID, SM_SOCKIT}, {"SMARTLIFE", T_DASH, SM_SOCKIT}, {"SMART LIFE", T_DASH, SM_SOCKIT}, {"TAPO_PLUG", T_DASH, SM_SOCKIT},
    {"WEMO.", T_ANY, SM_SOCKIT}, {"MEROSS_", T_ANY, SM_SOCKIT}, {"ITEAD-", T_ANY, SM_SOCKIT},
    {"ESP", T_HEX, SM_ESPY}, {"ESP32", T_WHOLE, SM_ESPY}, {"ESP32", T_DASH, SM_ESPY}, {"ESP8266", T_WHOLE, SM_ESPY},
    {"ESP8266", T_DASH, SM_ESPY}, {"TASMOTA", T_DASH, SM_ESPY}, {"WLED-AP", T_WHOLE, SM_ESPY}, {"WLED", T_HEX, SM_ESPY},
    {"ROOMBA-", T_ANY, SM_SWEEPLE},
    {"ARLO_VMB", T_ANY, SM_PEEKABOO}, {"NTGR_VMB", T_ANY, SM_PEEKABOO}, {"WYZE", T_DASH, SM_PEEKABOO}, {"BLINK", T_DASH, SM_PEEKABOO},
    {"EUFY", T_DASH, SM_PEEKABOO}, {"TAPO_CAM", T_DASH, SM_PEEKABOO},
    /* screens and printers */
    {"CHROMECAST", T_CODE, SM_STREEMO}, {"FIRE TV STICK", T_ANY, SM_STREEMO},
    {"[TV]", T_ANY, SM_TELLYVIS}, {"[LG]", T_ANY, SM_TELLYVIS}, {"VIZIOCASTDISPLAY", T_ANY, SM_TELLYVIS}, {"VIZIOCAST", T_DASH, SM_TELLYVIS},
    {"ROKU", T_DASH, SM_ROOKOO},
    {"HP-PRINT-", T_ANY, SM_INKLET}, {"HP-SETUP", T_ANY, SM_INKLET},
    /* phones sharing their data, with the name they came with */
    {"IPHONE", T_WHOLE, SM_HOTPUP}, {"IPAD", T_WHOLE, SM_HOTPUP}, {"IPHONE DE ", T_ANY, SM_HOTPUP}, {"IPAD DE ", T_ANY, SM_HOTPUP},
    {"ANDROIDAP", T_WHOLE, SM_HOTPUP}, {"ANDROIDAP", T_CODE, SM_HOTPUP}, {"PIXEL", T_DASH, SM_HOTPUP}, {"REDMI", T_DASH, SM_HOTPUP},
    {"ONEPLUS", T_DASH, SM_HOTPUP},
    /* cars */
    {"MYCHEVROLET", T_ANY, SM_VROOMY}, {"MYCHEVY", T_ANY, SM_VROOMY}, {"MYGMC", T_ANY, SM_VROOMY}, {"MYBUICK", T_ANY, SM_VROOMY},
    {"MYCADILLAC", T_ANY, SM_VROOMY}, {"AUDI_MMI", T_ANY, SM_VROOMY}, {"AUDI MMI", T_ANY, SM_VROOMY}, {"VW_WLAN", T_ANY, SM_VROOMY},
    {"VW WLAN", T_ANY, SM_VROOMY}, {"FORDPASS", T_ANY, SM_VROOMY}, {"UCONNECT", T_ANY, SM_VROOMY}, {"TOYOTA", T_HEX, SM_VROOMY},
    {"LEXUS", T_HEX, SM_VROOMY}, {"HYUNDAI", T_HEX, SM_VROOMY}, {"MBUX", T_HEX, SM_VROOMY}, {"VOLVO", T_HEX, SM_VROOMY},
    {"SUBARU", T_HEX, SM_VROOMY}, {"NISSAN", T_HEX, SM_VROOMY}, {"BMW", T_HEX, SM_VROOMY}, {"PORSCHE", T_HEX, SM_VROOMY},
    {"POLESTAR", T_HEX, SM_VROOMY},
};
/* the same for routers: these come after the checks for an open network and for extenders */
static const sm_name_rule_t s_router_names[] = {
    {"BELL", T_CODE, SM_BELLHOP}, {"ROGERS", T_CODE, SM_RODGIE}, {"TELUS", T_CODE, SM_TELLUX},
    {"TP-LINK_", T_ANY, SM_LINKLE}, {"TP-LINK", T_WHOLE, SM_LINKLE}, {"LINKSYS", T_WHOLE, SM_LINKLE}, {"LINKSYS", T_CODE, SM_LINKLE},
    {"NETGEAR", T_WHOLE, SM_NETTLE}, {"NETGEAR", T_CODE, SM_NETTLE}, {"NETGEAR-5G", T_WHOLE, SM_NETTLE}, {"NETGEAR-GUEST", T_WHOLE, SM_NETTLE},
    {"NETGEAR", T_CODE2, SM_NETTLE},
};

static bool is_digit(uint8_t c) { return (c >= '0') && (c <= '9'); }
static bool is_alnum(uint8_t c) { return is_digit(c) || ((up_(c) >= 'A') && (up_(c) <= 'Z')); }
static bool is_hex(uint8_t c) { return is_digit(c) || ((up_(c) >= 'A') && (up_(c) <= 'F')); }
static bool is_mark(uint8_t c) { return (c == ' ') || (c == '-') || (c == '_'); }

static bool rule_fits(const uint8_t *s, int n, const sm_name_rule_t *r)
{
    if (!starts_with(s, n, r->start))
    {
        return false;
    }
    int i = sm_len(r->start);
    if (r->then == T_ANY)
    {
        return true;
    }
    if (r->then == T_WHOLE)
    {
        return i == n;
    }
    if (r->then == T_ID)
    {
        int tail = 0;
        while ((tail < n - i) && is_hex(s[n - 1 - tail]))
        {
            tail++;
        }
        return (tail >= 6) && (tail < n - i) && (s[n - 1 - tail] == (uint8_t)'-');
    }
    const bool mark = (i < n) && is_mark(s[i]);
    if (!mark && (r->then != T_CODE) && (r->then != T_CODE2))
    {
        return false;
    }
    i += mark ? 1 : 0;
    int run = 0, digits = 0;
    bool hex = true;
    while ((i + run < n) && is_alnum(s[i + run]))
    {
        digits += is_digit(s[i + run]) ? 1 : 0;
        hex = hex && is_hex(s[i + run]);
        run++;
    }
    if (r->then == T_HEX)
    {
        return hex && (run >= 4) && (digits > 0) && ((i + run) == n);
    }
    if (r->then == T_CODE2)
    {
        return !mark && (run == 2) && (digits == 2);
    }
    return (run >= 3) && (digits > 0);
}

static uint8_t from_rules(const uint8_t *s, int n, const sm_name_rule_t *rules, int count)
{
    for (int k = 0; k < count; ++k)
    {
        if (rule_fits(s, n, &rules[k]))
        {
            return rules[k].type;
        }
    }
    return SM_TYPES;
}

static bool ends_with(const uint8_t *s, int n, const char *w)
{
    const int wl = sm_len(w);
    return (wl <= n) && starts_with(s + (n - wl), wl, w);
}

/* a gadget's own little network, for phones to connect to straight: DIRECT-, then its code and name */
static const char *const s_direct_printers[] = {"HP ", "HP-", "OFFICEJET", "DESKJET", "LASERJET", "ENVY", "EPSON", "CANON", "BROTHER",
                                                "_BR", "XEROX", "LEXMARK", "KYOCERA"};
static const char *const s_direct_tvs[] = {"BRAVIA", "WEBOS", "[TV]", "[LG]"};
static const char *const s_direct_streams[] = {"FIRETV", "FIRE TV", "ANDROID TV", "CHROMECAST"};

/* GoPro's GP and 8 numbers; a Samsung phone's Galaxy and its model; a phone that says whose it is */
static bool gopro_name(const uint8_t *s, int n)
{
    if ((n != 10) || !starts_with(s, n, "GP"))
    {
        return false;
    }
    for (int k = 2; k < n; ++k)
    {
        if (!is_digit(s[k]))
        {
            return false;
        }
    }
    return true;
}

static bool phone_name(const uint8_t *s, int n)
{
    if (ends_with(s, n, " IPHONE") || ends_with(s, n, " IPAD"))
    {
        return true;   /* Jordan's iPhone */
    }
    /* iPhone (2) */
    if ((starts_with(s, n, "IPHONE (") || starts_with(s, n, "IPAD (")) && ends_with(s, n, ")"))
    {
        return true;
    }
    if (starts_with(s, n, "GALAXY ") && (n >= 9))
    {
        const uint8_t c = up_(s[7]);
        return (((c == 'S') || (c == 'A') || (c == 'M') || (c == 'F')) && is_digit(s[8])) ||
               starts_with(s + 7, n - 7, "Z FOLD") || starts_with(s + 7, n - 7, "Z FLIP") || starts_with(s + 7, n - 7, "NOTE");
    }
    return starts_with(s, n, "MOTO G ") || starts_with(s, n, "MOTO EDGE ");
}

uint8_t sm_classify_ap(const sm_ap_t *aps, int n, int i)
{
    const sm_ap_t *a = &aps[i];
    const uint8_t *s = a->ssid;
    const int sl = a->ssid_len;
    /* what the POOM's own Wi-Fi listener already spotted for sure */
    if (a->camera)
    {
        return SM_PEEPER;
    }
    if (a->pwnagotchi)
    {
        return SM_GOTCHU;
    }
    if (a->pineapple)
    {
        return SM_HACKLE;
    }
    bool hidden = true;
    for (int k = 0; k < sl; ++k)
    {
        if (s[k] != 0U)
        {
            hidden = false;
        }
    }
    if (hidden)
    {
        return SM_SHYFI;
    }
    /* the maker code in its address */
    const uint8_t maker = from_oui(a->bssid);
    if (maker != SM_TYPES)
    {
        return maker;
    }
    /* the name it gave itself */
    if (starts_with(s, sl, "DIRECT-"))
    {
        if (starts_with(s, sl, "DIRECT-ROKU"))
        {
            return SM_ROOKOO;
        }
        if (any_word(s, sl, s_direct_streams, COUNT_OF(s_direct_streams)))
        {
            return SM_STREEMO;
        }
        if (any_word(s, sl, s_direct_tvs, COUNT_OF(s_direct_tvs)))
        {
            return SM_TELLYVIS;
        }
        if (any_word(s, sl, s_direct_printers, COUNT_OF(s_direct_printers)))
        {
            return SM_INKLET;
        }
        return SM_CLINGO;   /* some other gadget's own little network */
    }
    if (gopro_name(s, sl))
    {
        return SM_SNAPPER;
    }
    if (phone_name(s, sl))
    {
        return SM_HOTPUP;
    }
    const uint8_t own = from_rules(s, sl, s_names, COUNT_OF(s_names));
    if (own != SM_TYPES)
    {
        return own;
    }
    if (has_word(s, sl, "CANON_IJ_SETUP"))
    {
        return SM_INKLET;   /* a Canon printer waiting to be set up */
    }
    if (a->open)
    {
        return SM_GAPEY;
    }
    if (ends_with(s, sl, "_EXT") || (starts_with(s, sl, "TP-LINK") && has_word(s, sl, "EXTENDER")))
    {
        return SM_ECHOWL;   /* the ending extenders add to a network's name */
    }
    const uint8_t router = from_rules(s, sl, s_router_names, COUNT_OF(s_router_names));
    if (router != SM_TYPES)
    {
        return router;
    }
    /* the same network from a second box nearby, on the same band: the strongest is the router,
       the others are extenders or mesh points (two radios in one box sit next to each other in
       address, so those don't count) */
    const bool band5 = a->channel > 14U;
    for (int j = 0; j < n; ++j)
    {
        const sm_ap_t *o = &aps[j];
        if ((j == i) || ((o->channel > 14U) != band5) || (o->ssid_len != a->ssid_len))
        {
            continue;
        }
        bool same = true;
        for (int k = 0; k < sl; ++k)
        {
            if (o->ssid[k] != s[k])
            {
                same = false;
                break;
            }
        }
        int diff = 0;
        for (int k = 0; k < 6; ++k)
        {
            diff += (o->bssid[k] != a->bssid[k]) ? 1 : 0;
        }
        const bool sibling = (diff == 1) && (o->bssid[0] == a->bssid[0]);
        if (same && !sibling && ((o->rssi > a->rssi) || ((o->rssi == a->rssi) && (j < i))))
        {
            return SM_ECHOWL;
        }
    }
    return SM_ROUTLET;
}

uint8_t sm_classify_sta(const uint8_t mac[6], bool has_ap)
{
    const uint8_t maker = from_oui(mac);
    if (maker != SM_TYPES)
    {
        return maker;
    }
    return has_ap ? SM_CLINGO : SM_SNIFFLE;
}

/* what a Bluetooth gadget says it is (its "appearance": a kind and a sub-kind from Bluetooth's own
   list), or SM_TYPES. Health and mobility gear (blood pressure, glucose, insulin, hearing aids,
   wheelchairs and the like) is left out on purpose: nobody wants that caught as a beast. */
static uint8_t from_appearance(uint16_t ap)
{
    const unsigned sub = ap & 0x3FU;
    switch (ap >> 6)
    {
        case 1: return SM_DIALO;                                   /* phone */
        case 2:                                                    /* computer */
            if ((sub == 3U) || (sub == 11U)) return SM_LAPLET;    /* laptop, convertible */
            if ((sub == 7U) || (sub == 12U)) return SM_SLABBIT;   /* tablet, detachable */
            if ((sub == 1U) || (sub == 9U) || (sub == 14U) || (sub == 15U)) return SM_TOWERBY;   /* desktop, all-in-one, mini, stick */
            return SM_TYPES;
        case 3: return SM_TICKLET;                                 /* watch */
        case 4: return SM_TOCKY;                                   /* clock */
        case 5: return SM_GAWKY;                                   /* display */
        case 6: return SM_REMMY;                                   /* remote control */
        case 8: case 9: return SM_TAGLING;                         /* tag, key ring */
        case 10: return SM_PLAYPUP;                                /* media player */
        case 11: return SM_BARKODE;                                /* barcode scanner */
        case 13: return SM_THUMPY;                                 /* heart rate sensor */
        case 15:                                                   /* keyboards, mice, game controllers */
            if (sub == 1U) return SM_CLACKER;
            if ((sub == 2U) || (sub == 9U)) return SM_SQUEAKS;    /* mouse, touchpad */
            if ((sub == 3U) || (sub == 4U)) return SM_PADDLER;    /* joystick, gamepad */
            if (sub == 10U) return SM_REMMY;                       /* presentation remote */
            if (sub == 8U) return SM_BARKODE;                      /* barcode scanner */
            return SM_CLICKIT;
        case 17: return SM_STRIDO;                                 /* running and walking sensor */
        case 18: return SM_SPOKEY;                                 /* cycling sensor */
        case 19: return SM_FLIPSY;                                 /* switch or button */
        case 20:                                                   /* network device */
            if (sub == 1U) return SM_ROUTLET;
            if ((sub == 2U) || (sub == 3U)) return SM_ECHOWL;      /* mesh */
            return SM_TYPES;
        case 21:                                                   /* sensor */
            switch (sub)
            {
                case 0x06U: case 0x09U: case 0x0AU: case 0x0FU: case 0x18U: return SM_SMOGGLE;   /* smoke, CO, CO2, fire, flame */
                case 0x05U: case 0x0EU: return SM_DRIPPET;                                        /* leak, rain */
                case 0x01U: case 0x07U: case 0x08U: case 0x11U: return SM_TATTLER;               /* motion, occupancy, contact, proximity */
                case 0x02U: case 0x03U: case 0x04U: case 0x0BU: case 0x10U: return SM_WEATHERBY; /* air, temperature, humidity, light, wind */
                default: return SM_TYPES;
            }
        case 22: case 31: return SM_BULBEE;                        /* light fixture, light source */
        case 23: return SM_BREEZLE;                                /* fan */
        case 24:                                                   /* heating and cooling */
            if (sub == 1U) return SM_THERMOTH;
            if ((sub == 2U) || (sub == 3U)) return SM_DAMPLE;      /* humidifier, dehumidifier */
            return (sub == 0U) ? SM_TYPES : SM_HEATHER;
        case 25: return SM_CHILLY;                                 /* air conditioning */
        case 26: return SM_DAMPLE;                                 /* humidifier */
        case 27: return SM_HEATHER;                                /* heating */
        case 28:                                                   /* access control */
            if ((sub == 2U) || (sub == 7U)) return SM_GARAGOO;     /* garage door, gate */
            if ((sub == 0U) || (sub == 1U) || (sub == 4U) || (sub == 8U) || (sub == 9U)) return SM_LOCKJAW;
            return SM_TYPES;
        case 29:                                                   /* motorized device */
            if (sub == 1U) return SM_GARAGOO;                      /* gate */
            if ((sub >= 2U) && (sub <= 5U)) return SM_BLINDY;      /* awning, blinds, curtains, screen */
            return SM_TYPES;
        case 30:                                                   /* power */
            if ((sub >= 1U) && (sub <= 3U)) return SM_SOCKIT;      /* outlet, power strip, plug */
            if (sub == 9U) return SM_JUICY;                        /* power bank */
            return SM_TYPES;
        case 32: return SM_BLINDY;                                 /* window covering */
        case 33: return (sub == 2U) ? SM_BARRUMBLE : SM_WOOFLE;    /* soundbar, or another speaker */
        case 34: return SM_HOLLER;                                 /* microphone, alarm, bell, horn, PA */
        case 35:                                                   /* vehicle */
            if ((sub == 1U) || (sub == 8U) || (sub == 9U)) return SM_VROOMY;   /* car, light vehicle, quad */
            if ((sub >= 3U) && (sub <= 7U)) return SM_ZOOMLET;     /* motorbike, scooter, moped */
            if ((sub == 2U) || ((sub >= 10U) && (sub <= 15U))) return SM_BIGRIG;   /* truck, bus, tractor, camper */
            return SM_TYPES;
        case 36:                                                   /* household appliance */
            switch (sub)
            {
                case 1U: case 2U: return SM_FRIDGET;
                case 3U: return SM_OVENNA;
                case 4U: return SM_ZAPPO;
                case 6U: return SM_SUDSY;
                case 7U: return SM_TUMBLY;
                case 8U: return SM_PERKY;
                case 5U: case 9U: case 10U: case 11U: case 14U: case 15U: return SM_KETTLEBY;   /* toaster, iron, hair tools, rice cooker, steamer */
                case 12U: return SM_DUSTBUN;
                case 13U: return SM_SWEEPLE;
                default: return SM_TYPES;
            }
        case 37: return ((sub >= 2U) && (sub <= 4U)) ? SM_CUPPLE : SM_PODLING;   /* headset, headphones, neckband; or earbuds */
        case 39: return SM_AMPY;                                   /* audio and video gear */
        case 40:                                                   /* display equipment */
            if (sub == 1U) return SM_TELLYVIS;
            if (sub == 2U) return SM_GAWKY;
            if (sub == 3U) return SM_BEAMSY;
            return SM_TYPES;
        case 42: return SM_CONSOLLY;                               /* gaming */
        case 43: return SM_PRICKLE;                                /* signage, shelf labels */
        case 81: return SM_WAYPUP;                                 /* location pods and displays for outdoor sports */
        case 82: case 83: return SM_TORKY;                         /* measuring tools, clamps and torque tools */
        default: return SM_TYPES;
    }
}

/* Microsoft's own nearby-device beacon names what sort of device sent it (Microsoft's CDP rules) */
static uint8_t from_microsoft(const uint8_t *v, int vl)
{
    if ((vl < 4) || (v[2] != 1U))
    {
        return SM_TYPES;
    }
    switch (v[3] & 0x1FU)
    {
        case 1U: return SM_CONSOLLY;             /* Xbox */
        case 6U: case 7U: return SM_BUZZBY;      /* iPhone, iPad */
        case 8U: case 11U: return SM_DIALO;      /* Android or Windows phone */
        case 9U: return SM_TOWERBY;              /* Windows desktop */
        case 15U: return SM_LAPLET;              /* Windows laptop */
        case 16U: return SM_SLABBIT;             /* Windows tablet */
        default: return SM_TYPES;
    }
}

/* Tesla keys: "S", 16 letters and numbers, then "C" */
static bool tesla_name(const uint8_t *v, int n)
{
    if ((n != 18) || (v[0] != 'S') || (v[17] != 'C'))
    {
        return false;
    }
    for (int k = 1; k < 17; ++k)
    {
        const uint8_t c = v[k];
        if (!(((c >= '0') && (c <= '9')) || ((c >= 'a') && (c <= 'f'))))
        {
            return false;
        }
    }
    return true;
}

/* a 16-bit service number: what it says, or SM_TYPES. Meta's numbers only count if nothing says
   it's someone else's (the POOM's own rule), so they're noted rather than decided here. */
static uint8_t from_uuid16(uint16_t uuid, const uint8_t *data, int dl, bool *meta, bool *not_meta, bool *eddy)
{
    switch (uuid)
    {
        case 0xFD5AU: *not_meta = true; return SM_TAGWAG;            /* Samsung SmartTag */
        case 0xFD69U: case 0xFEF3U: *not_meta = true; return SM_TYPES;
        case 0xFEECU: case 0xFEEDU: return SM_TILEBUG;               /* Tile */
        case 0xFE2CU: return SM_PODLING;                             /* Fast Pair: earbuds and headphones */
        case 0xFD44U: case 0xFCB2U: return SM_TAGLING;               /* Find My trackers from other makers */
        case 0xFEAAU:
            /* Eddystone: frames 0x40 and 0x41 are Google's Find Hub trackers, the rest are beacons */
            if ((data != 0) && (dl >= 3) && ((data[2] == 0x40U) || (data[2] == 0x41U)))
            {
                return SM_TAGLING;
            }
            if (data != 0)
            {
                return SM_BEEKON;
            }
            *eddy = true;   /* only listed: its service data, if it sends any, says which */
            return SM_TYPES;
        case 0xFFFAU: return SM_WHIRLY;                              /* drone Remote ID */
        case 0x3081U: case 0x3082U: case 0x3083U: return SM_FLIPPO;  /* Flipper Zero */
        case 0xFD5FU: case 0xFEB7U: case 0xFEB8U: *meta = true; return SM_TYPES;   /* Meta */
        case 0x1812U: return SM_CLICKIT;                             /* keyboard, mouse */
        case 0x180DU: return SM_THUMPY;                              /* heart rate */
        case 0x1814U: return SM_STRIDO;                              /* running and walking speed */
        case 0x1816U: return SM_SPOKEY;                              /* cycling speed and cadence */
        default: return SM_TYPES;
    }
}

/* services many different gadgets offer: on their own they're the best answer there is, but what a
   gadget says it is comes first */
static bool only_part(uint8_t t)
{
    return (t == SM_CLICKIT) || (t == SM_PODLING) || (t == SM_THUMPY) || (t == SM_STRIDO) || (t == SM_SPOKEY);
}

/* the unwanted-tracker service (DULT) that trackers from any maker can carry, as sent (low byte first) */
static const uint8_t s_dult[16] = {0x85, 0x2A, 0x9F, 0x57, 0xC5, 0x2A, 0xED, 0x88, 0x26, 0xC2, 0xF4, 0x12, 0x01, 0x00, 0x19, 0x15};
/* Bluetooth's base number: a 16-bit service written out long */
static const uint8_t s_base[12] = {0xFB, 0x34, 0x9B, 0x5F, 0x80, 0x00, 0x00, 0x80, 0x00, 0x10, 0x00, 0x00};

static bool same_bytes(const uint8_t *a, const uint8_t *b, int n)
{
    for (int k = 0; k < n; ++k)
    {
        if (a[k] != b[k])
        {
            return false;
        }
    }
    return true;
}

static bool all_digits(const uint8_t *v, int n)
{
    for (int k = 0; k < n; ++k)
    {
        if ((v[k] < '0') || (v[k] > '9'))
        {
            return false;
        }
    }
    return n > 0;
}

/* the names Flock's cameras and their battery packs use over Bluetooth (the POOM's own rule) */
static bool flock_name(const uint8_t *v, int n)
{
    if ((n == 18) && starts_with(v, n, "PENGUIN-") && all_digits(v + 8, 10))
    {
        return true;
    }
    if ((n == 14) && starts_with(v, n, "FS EXT BATTERY"))
    {
        return true;
    }
    return (n == 10) && all_digits(v, 10);
}

static const char *const s_hc_names[] = {"HC-03", "HC-05", "HC-06", "HC-08"};
static const char *const s_tracker_names[] = {"CHIPOLO", "PEBBLEBEE"};
static const char *const s_bodycam_names[] = {"AXON BODY", "WATCHGUARD"};
static const char *const s_meta_names[] = {"RAY-BAN", "RAYBAN"};

uint8_t sm_classify_ble(const uint8_t *adv, int len, const uint8_t addr[6], bool public_addr)
{
    uint8_t found = SM_TYPES;   /* a maker's general kind, kept unless something says more */
    bool meta = false, not_meta = false;   /* a Meta number heard, something else's number heard */
    bool eddy = false;                     /* an Eddystone number listed, with no data saying which kind */
    bool glasses = false, aircraft = false; /* it says it's glasses or an aircraft: other clues come first */
    bool flock_co = false, named = false, flocky = false;
    /* A service (like the keyboard and mouse one) or a general answer only says part of it. Keep it,
       and read on: its appearance or name may say just what it is, whichever comes first. */
    uint8_t part = SM_TYPES;
    bool pad = false;                       /* it says it's a gamepad: its name may say which */
    int i = 0;
    while (i + 1 < len)
    {
        int l = adv[i];
        if (l == 0)
        {
            break;
        }
        if (i + 1 + l > len)
        {
            l = len - i - 1;   /* cut short: read what's there */
        }
        const uint8_t type = adv[i + 1];
        const uint8_t *v = &adv[i + 2];
        const int vl = l - 1;
        if (((type == 0x08U) || (type == 0x09U)) && (vl > 0))
        {
            /* its name */
            named = true;
            flocky = flock_name(v, vl);
            if (starts_with(v, vl, "FLIPPER"))
            {
                return SM_FLIPPO;
            }
            if (any_word(v, vl, s_hc_names, COUNT_OF(s_hc_names)))
            {
                return SM_HICCUP;
            }
            if (any_word(v, vl, s_bodycam_names, COUNT_OF(s_bodycam_names)))
            {
                return SM_SHIELDY;
            }
            if (any_word(v, vl, s_tracker_names, COUNT_OF(s_tracker_names)))
            {
                return SM_TAGLING;
            }
            if (any_word(v, vl, s_meta_names, COUNT_OF(s_meta_names)))
            {
                return SM_SPECKS;
            }
            if (has_word(v, vl, "SOUNDBAR"))
            {
                return SM_BARRUMBLE;
            }
            if (has_word(v, vl, "XBOX"))
            {
                return SM_BLINKPAD;   /* Xbox controllers say XBOX in their name while they pair or reconnect */
            }
            if (tesla_name(v, vl))
            {
                return SM_VOLTSY;
            }
        }
        else if ((type == 0x19U) && (vl >= 2))
        {
            const uint16_t ap = (uint16_t)(v[0] | (v[1] << 8));
            /* glasses: Meta's and Snap's own numbers say which glasses, so wait for them. Aircraft:
               a drone's Remote ID says drone, so wait for that too */
            if ((ap >> 6) == 7U) glasses = true;
            if ((ap >> 6) == 38U) aircraft = true;
            const uint8_t t = from_appearance(ap);
            if (t == SM_PADDLER)
            {
                pad = true;
            }
            else if (t == SM_CLICKIT)
            {
                part = t;
            }
            else if (t != SM_TYPES)
            {
                return t;
            }
        }
        else if ((type == 0xFFU) && (vl >= 2))
        {
            const uint16_t company = (uint16_t)(v[0] | (v[1] << 8));
            const uint8_t sub = (vl >= 3) ? v[2] : 0U;
            switch (company)
            {
                case 0x004CU:   /* Apple */
                    not_meta = true;
                    if (sub == 0x12U) return SM_TAGLING;     /* Find My: AirTags and lost Apple gear */
                    if (sub == 0x07U) return SM_BUDDLE;      /* AirPods and Beats */
                    if (sub == 0x02U) return SM_BEEKON;      /* iBeacon */
                    if (found == SM_TYPES) found = SM_BUZZBY; /* iPhones, iPads, watches, Macs */
                    break;
                case 0x0006U:   /* Microsoft: only its device beacon says what sort of device */
                {
                    not_meta = true;
                    const uint8_t t = from_microsoft(v, vl);
                    if (t != SM_TYPES)
                    {
                        return t;
                    }
                    break;
                }
                case 0x00E0U: if (found == SM_TYPES) found = SM_DROIDLE; break;  /* Google */
                case 0x0075U: if (found == SM_TYPES) found = SM_GALAXO; break;   /* Samsung */
                /* a maker's number only says who made it, so what it is (its appearance or services)
                   wins if it says so too */
                case 0x0087U: if (found == SM_TYPES) found = SM_GARMOOSE; break;   /* Garmin */
                case 0x018EU: if (found == SM_TYPES) found = SM_FITLING; break;    /* Fitbit */
                case 0x009EU: case 0x0057U: if (found == SM_TYPES) found = SM_HUMBUG; break;   /* Bose, Harman (JBL) */
                case 0x0171U: if (found == SM_TYPES) found = SM_EMBERLY; break;    /* Amazon */
                case 0x022BU: return SM_VOLTSY;      /* Tesla */
                case 0x01ABU: case 0x058EU: case 0x0D53U: meta = true; break;   /* Meta's numbers */
                case 0x01DAU: if (found == SM_TYPES) found = SM_CLICKIT; break;    /* Logitech */
                case 0x03C2U: return SM_GOGGLY;      /* Snap: Spectacles glasses */
                case 0x05A7U: return SM_BOOMBO;      /* Sonos speakers */
                case 0x09C8U: flock_co = true; break; /* the maker number Flock's cameras use */
                default: break;
            }
        }
        else if (((type == 0x02U) || (type == 0x03U) || (type == 0x16U)) && (vl >= 2))
        {
            for (int k = 0; k + 1 < vl; k += 2)
            {
                const uint16_t uuid = (uint16_t)(v[k] | (v[k + 1] << 8));
                const uint8_t t = from_uuid16(uuid, (type == 0x16U) ? v : 0, vl, &meta, &not_meta, &eddy);
                if (only_part(t))
                {
                    part = (part == SM_TYPES) ? t : part;
                }
                else if (t != SM_TYPES)
                {
                    return t;
                }
                if (type == 0x16U)
                {
                    break;   /* service data: only its first two bytes name the service */
                }
            }
        }
        else if (((type == 0x06U) || (type == 0x07U) || (type == 0x21U)) && (vl >= 16))
        {
            /* long (128-bit) service numbers */
            for (int k = 0; k + 15 < vl; k += 16)
            {
                const uint8_t *u = &v[k];
                if (same_bytes(u, s_dult, 16))
                {
                    return SM_TAGLING;
                }
                if (same_bytes(u, s_base, 12) && (u[14] == 0U) && (u[15] == 0U))
                {
                    const uint8_t t = from_uuid16((uint16_t)(u[12] | (u[13] << 8)), 0, 0, &meta, &not_meta, &eddy);
                    if (only_part(t))
                    {
                        part = (part == SM_TYPES) ? t : part;
                    }
                    else if (t != SM_TYPES)
                    {
                        return t;
                    }
                }
                if (type == 0x21U)
                {
                    break;
                }
            }
        }
        i += 1 + l;
    }
    /* Flock's cameras over Bluetooth: their maker number, with one of their names or no name */
    if (flock_co && (flocky || !named))
    {
        return SM_PEEPER;
    }
    if (meta && !not_meta)
    {
        return SM_SPECKS;
    }
    if (eddy)
    {
        return SM_BEEKON;
    }
    if (glasses)
    {
        /* Ray-Ban and Oakley glasses with a real address carry Luxottica's maker code */
        return (public_addr && (addr != 0) && (from_oui(addr) == SM_SPECKS)) ? SM_SPECKS : SM_SQUINTY;
    }
    if (aircraft)
    {
        return SM_SKYWHALE;
    }
    if (pad)
    {
        return SM_PADDLER;
    }
    if (part != SM_TYPES)
    {
        return part;
    }
    /* a maker's real address names the maker (Axon body cameras, Teslas, ...) */
    if (public_addr && (addr != 0))
    {
        const uint8_t maker = from_oui(addr);
        if (maker != SM_TYPES)
        {
            return maker;
        }
    }
    return (found == SM_TYPES) ? SM_BLIPPET : found;
}

/* A pack of Remote ID messages starts with its type (15) and version, the size of each message (25)
   and how many there are (1 to 9), and all of them must really be there. */
static bool drone_pack(const uint8_t *p, int left)
{
    return (left >= 3) && ((p[0] >> 4) == 15U) && (p[1] == 25U) && (p[2] >= 1U) && (p[2] <= 9U) &&
           (left >= (3 + (int)p[2] * 25));
}

/* Drones send their Remote ID over Wi-Fi in one of two ways: tucked into a network's beacon, under a
   code for drone IDs, or as a Wi-Fi Aware message to everyone, for the drone ID service. */
bool sm_drone_frame(const uint8_t *f, int len)
{
    static const uint8_t makers[6][3] = {{0xFAU, 0x0BU, 0xBCU}, {0x90U, 0x3AU, 0xE6U}, {0x50U, 0x6FU, 0x9AU},
                                         {0x60U, 0x60U, 0x1FU}, {0x48U, 0x1CU, 0xB9U}, {0x34U, 0xD2U, 0x62U}};
    static const uint8_t everyone[6] = {0x51U, 0x6FU, 0x9AU, 0x01U, 0x00U, 0x00U};
    static const uint8_t aware[6] = {0x04U, 0x09U, 0x50U, 0x6FU, 0x9AU, 0x13U};
    static const uint8_t service[6] = {0x88U, 0x69U, 0x19U, 0x9DU, 0x92U, 0x09U};
    if ((f == 0) || (len < 36))
    {
        return false;
    }
    if (f[0] == 0x80U)   /* a beacon: look through its parts */
    {
        for (int i = 36; (i + 2) <= len;)
        {
            const int n = f[i + 1];
            const uint8_t *d = &f[i + 2];
            if ((i + 2 + n) > len)
            {
                return false;
            }
            if ((f[i] == 0xDDU) && (n >= 8) && (d[3] == 0x0DU))
            {
                for (int k = 0; k < 6; ++k)
                {
                    if (same_bytes(d, makers[k], 3) && drone_pack(&d[5], n - 5))
                    {
                        return true;
                    }
                }
            }
            i += 2 + n;
        }
        return false;
    }
    if ((f[0] == 0xD0U) && same_bytes(&f[4], everyone, 6) && same_bytes(&f[24], aware, 6))
    {
        for (int i = 30; (i + 3) <= len;)
        {
            const int n = (int)f[i + 1] | ((int)f[i + 2] << 8);
            if ((i + 3 + n) > len)
            {
                return false;
            }
            /* service id, instance, requestor, control, the length of what follows, a counter, the pack */
            if ((f[i] == 0x03U) && (n >= 14) && same_bytes(&f[i + 3], service, 6) && drone_pack(&f[i + 3 + 11], n - 11))
            {
                return true;
            }
            i += 3 + n;
        }
    }
    return false;
}
