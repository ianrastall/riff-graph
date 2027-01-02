// The riffs that are written down as text; see rg_book.h for how to read them.
//
// All four bars of every riff go with the same chords, A minor, F, C and G, so that any riff can meet any other.
// Later additions go at the end, so a riff never changes its number.
#include "rg_book.h"

const signed char rg_note_sets[N_SETS][4][8] = {
    [N_LOW] = {{33, 40, 45, 43, 36, 31, 38, 28}, {29, 36, 41, 38, 33, 35, 31, 36}, {36, 43, 48, 45, 40, 33, 38, 31}, {31, 38, 43, 41, 35, 35, 33, 26}},
    [N_CHORD] = {{57, 60, 64, 67, 69, 72, 76, 45}, {53, 57, 60, 64, 65, 69, 72, 41}, {55, 60, 64, 67, 72, 76, 79, 48}, {55, 57, 62, 67, 69, 74, 79, 43}},
    [N_MID] = {{57, 60, 64, 69, 72, 76, 79, 81}, {57, 60, 65, 69, 72, 77, 81, 84}, {60, 64, 67, 72, 76, 79, 84, 88}, {57, 62, 67, 69, 74, 79, 81, 86}},
    [N_WIDE] = {{45, 52, 57, 60, 64, 69, 72, 76}, {41, 48, 53, 57, 60, 65, 69, 72}, {48, 55, 60, 64, 67, 72, 76, 79}, {43, 50, 55, 62, 67, 69, 74, 79}},
    [N_HIGH] = {{69, 72, 76, 79, 81, 84, 88, 91}, {65, 69, 72, 77, 81, 84, 89, 93}, {67, 72, 76, 79, 84, 88, 91, 96}, {67, 69, 74, 79, 81, 86, 91, 93}},
    [N_STRINGS] = {{0, 45, 52, 57, 60, 64}, {41, 48, 53, 57, 60, 64}, {0, 48, 52, 55, 60, 64}, {43, 0, 50, 57, 62, 67}},
};

#define HIT(drum, amp, pan, at) {KIT_DRUMS, HIT_##drum, N_NONE, amp, pan, 0, at}
#define CUT(drum, amp, pan, steps, at) {KIT_DRUMS, HIT_##drum, N_NONE, amp, pan, steps, at}
#define FIG(who, notes, amp, pan, ring, at) {KIT_##who, 0, N_##notes, amp, pan, ring, at}
#define TUNE(who, amp, pan, ring, at) {KIT_##who, 0, N_NONE, amp, pan, ring, at}
#define RIFF(name, family, bars, beats, ...) {{name, RG_##family, bars, beats}, 0, {__VA_ARGS__}},
#define ECHO(name, family, bars, beats, echo, ...) {{name, RG_##family, bars, beats}, echo, {__VA_ARGS__}},

const rg_page rg_book[RG_RIFFS - RG_IN_CODE] = {
// --- Drums -----------------------------------------------------------------
RIFF("Gravel Drive", DRUMS, 2, 4,
    HIT(KICK, 1, 0, "X..x ..X. ..x. ...x X..x ..X. .... X..."), HIT(SNARE, .62f, .05f, ".... X... .... X... .... X... ..x. X..."),
    HIT(GHOST, .25f, .05f, "..o. ...x .x.. ..x. ..o. ...x .... ..xo"), HIT(SOFT_HAT, .22f, .3f, "X.xo X.xo X.xo X.xo X.xo X.xo X.xo X.x."))
RIFF("Milk Float", DRUMS, 2, 4,
    HIT(SOFT_KICK, .95f, 0, "X... .... X... ..x. X... .... X..x ...."), HIT(CROSS_STICK, .5f, .1f, ".... X... .... X... .... X... .... X..o"),
    HIT(SHAKE_DOWN, .2f, -.3f, "X.o. x.o. X.o. x.o. X.o. x.o. X.o. x.o."), HIT(PEDAL_HAT, .22f, .3f, "..X. ..X. ..X. ..X. ..X. ..X. ..X. ..X."))
RIFF("Odd Socks", DRUMS, 2, 4,
    HIT(KICK, 1, 0, "X... ...X .... X... ...X .... X... ...."), HIT(SNARE, .6f, .05f, ".... X... ..X. .... .... X... .... X..."),
    HIT(HAT, .2f, .3f, "X.x. x.X. x.x. X.x. x.X. x.x. X.x. x.x."), HIT(GHOST, .22f, .05f, ".... .... ...x ..o. .... ..x. .x.. ..xx"))
RIFF("Roof Rack", DRUMS, 2, 4,
    HIT(KICK, 1, 0, "X... X... X... X... X... X... X... X.x."), HIT(CLAP, .46f, -.1f, ".... X... .... X... .... X... .... X..."),
    CUT(OPEN_HAT, .17f, .3f, 2, "..X. ..X. ..X. ..X. ..X. ..X. ..X. ..X."), HIT(SOFT_HAT, .18f, .3f, "X..o X..o X..o X..o X..o X..o X..o X..o"))
RIFF("Short Cut", DRUMS, 2, 4,
    HIT(KICK, 1, 0, "X.x. ...x .xX. .... X.x. ...x ..X. x..."), HIT(SNARE, .64f, .05f, ".... X... .... X... .... X..x .... X..."),
    HIT(GHOST, .26f, .05f, "...x ..o. x..x ..o. ...x .... x..x .oxo"), HIT(RIDE, .2f, .35f, "X.x. X.x. X.x. X.x. X.x. X.x. X.x. X.x."))
RIFF("Wind Tunnel", DRUMS, 2, 4,
    HIT(KICK, 1, 0, "X... .... ..X. .... .... ..x. X... ...."), HIT(SNARE, .66f, .05f, ".... .... X... .... .... .... X... ..o."),
    HIT(SOFT_HAT, .2f, .3f, "XoxoXoxoXoxoXoxoXoxoXoxoXoxoXoxo"), HIT(LOW_TOM, .46f, -.25f, ".... .... .... ...x .... .... .... .x.x"))
RIFF("Brass Kettle", DRUMS, 2, 4,
    HIT(RIDE, .26f, .3f, "X..x X..x X..x X..x X..x X..x X..x X..x"), HIT(RIDE_BELL, .13f, .3f, "X... .... X... .... X... .... X... ...."),
    HIT(KICK, .95f, 0, "X... .... ..x. ...x X... .... ..x. ...."), HIT(SNARE, .5f, .05f, ".... X... .... X... .... X... .... X.o."), HIT(PEDAL_HAT, .24f, .3f, ".... X... .... X... .... X... .... X..."))
RIFF("Pots and Pans", DRUMS, 2, 4,
    HIT(KICK, 1, 0, "X... ..x. .... .... X... ..x. ..X. ...."), HIT(HIGH_TOM, .46f, .25f, "...x .... x..x .... ...x .... x... x.x."),
    HIT(LOW_TOM, .55f, -.25f, "..x. ...x .... ..x. ..x. ...x .... .x.x"), HIT(CROSS_STICK, .46f, .1f, ".... X... .... X... .... X... .... X..."), HIT(HAT, .18f, .3f, "X.x. X.x. X.x. X.x. X.x. X.x. X.x. X.x."))
RIFF("Merry Dance", DRUMS, 2, 3,
    HIT(KICK, 1, 0, "X... ..x. .... X... .... ...."), HIT(SNARE, .55f, .05f, ".... .... X... .... .... X..."),
    HIT(GHOST, .28f, .05f, ".... x.ox ..o. .... x.ox ..ox"), HIT(SOFT_HAT, .2f, .3f, "X.x. X.x. X.x. X.x. X.x. X.x."))
RIFF("Rope Bridge", DRUMS, 2, 3,
    HIT(KICK, 1, 0, "X..x .... ..x. X..x .... ...."), HIT(CROSS_STICK, .5f, .1f, ".... ..X. .... .... ..X. ..o."),
    HIT(HAT, .2f, .3f, "X..x ..X. .x.. X..x ..X. .x.."), HIT(HIGH_TOM, .36f, .2f, ".... .... X... .... .... X.x."))
RIFF("Toy Soldier", DRUMS, 2, 3,
    HIT(SNARE, .5f, .05f, "X... x... x... X... x... x.x."), HIT(GHOST, .42f, .05f, "..xx ..x. ..xx ..xx ..x. .x.x"),
    HIT(SOFT_KICK, .8f, 0, "X... .... .... X... .... ...."), HIT(PEDAL_HAT, .26f, .3f, ".... X... X... .... X... X..."))
RIFF("Slack Water", DRUMS, 2, 3,
    HIT(SOFT_KICK, .95f, 0, "X... .... .... ..x. .... ...."), HIT(RIDE, .24f, .35f, "X... x... x..x X... x... x..."),
    HIT(CROSS_STICK, .42f, .1f, ".... .... X... .... .... X..."), HIT(SHAKE_DOWN, .14f, -.35f, "X.o. X.o. X.o. X.o. X.o. X.o."))
RIFF("Pepper Mill", DRUMS, 2, 3,
    HIT(KICK, 1, 0, "X... X... X... X... X... X..."), HIT(CLAP, .44f, -.1f, ".... .... X... .... .... X..."),
    HIT(SOFT_HAT, .22f, .3f, "XoxoXoxoXoxoXoxoXoxoXoxo"), CUT(OPEN_HAT, .15f, .3f, 2, ".... .... .... .... .... ..X."))
RIFF("Swing Boat", DRUMS, 2, 3,
    HIT(KICK, 1, 0, "X... .x.. .... x..X .... ...."), HIT(SNARE, .62f, .05f, ".... .... X... .... ..X. ...."),
    HIT(GHOST, .24f, .05f, "..x. ...o ...x ..o. .... .xox"), HIT(HAT, .2f, .3f, "X.x. X.x. X.x. X.x. X.x. X.x."))

// --- Bass ------------------------------------------------------------------
RIFF("Pocket Watch", BASS, 4, 4, FIG(BASS, LOW, 1, 0, -.2f, "A..0..1. C.1.0.f."))
RIFF("Brown Boots", BASS, 4, 4, FIG(PICK_BASS, LOW, 1, 0, -.3f, "A.a.0.a. 1.a.0.c. A.a.0.a. 1.c.d.f."))
RIFF("Low Bridge", BASS, 4, 4, FIG(DOUBLE_BASS, LOW, 1, 0, -.2f, "A....... 1...0... A....... 1...5..."))
RIFF("Tow Rope", BASS, 4, 4, FIG(VINTAGE_BASS, LOW, 1, 0, -.2f, "A.....0. 1...C... A.....0. 1...5..."))
RIFF("Soft Shoe", BASS, 4, 4, FIG(DOUBLE_BASS, LOW, 1, 0, -.1f, "A...4... 1..a5... A...1... 3..b5..."))
RIFF("Ferry Steps", BASS, 4, 4, FIG(BASS, LOW, 1, 0, -.2f, "A.1.2.1. A.1.2.f."))
RIFF("Back Pocket", BASS, 4, 4, FIG(BASS, LOW, 1, 0, 0, "A,.a,.0, ..A,1,3, A,.a,.0, ..A,2,f,"))
RIFF("Heavy Coat", BASS, 4, 4, FIG(VINTAGE_BASS, LOW, 1, 0, -.2f, "A....... ....0.5."))
RIFF("Rubber Ball", BASS, 4, 4, FIG(BASS, LOW, 1, 0, -.5f, "A.c.A.c. A.c.B.c."))
RIFF("Garden Hose", BASS, 4, 4, FIG(VINTAGE_BASS, LOW, 1, 0, -.2f, "A..1..2. .1..0.f."))
RIFF("Late Shift", BASS, 4, 4, FIG(DOUBLE_BASS, LOW, 1, 0, -.2f, "A.....1. 0.....5."))
RIFF("Clay Pipe", BASS, 4, 4, FIG(PICK_BASS, LOW, 1, 0, -.3f, "A..a..0. ,.0.1.2."))
RIFF("Under the Stairs", BASS, 4, 4, FIG(PIANO_FIRM, LOW, 1, 0, 1, "A...1... 2...1..."))
RIFF("Slow Tractor", BASS, 4, 4, FIG(VINTAGE_BASS, LOW, 1, 0, -.6f, "A...a... 0...b..."))
RIFF("Wooden Leg", BASS, 4, 4, FIG(DOUBLE_BASS, LOW, 1, 0, -.1f, "A..0.... 1..0..5."))
RIFF("Cobblestones", BASS, 4, 4, FIG(PICK_BASS, LOW, 1, 0, -.3f, "A.aaA.a. A.aaB.c."))
RIFF("Crab Walk", BASS, 4, 4, FIG(PICK_BASS, LOW, 1, 0, -.2f, "A.6.4.6. 1.4.6.5."))
RIFF("Long Shadow", BASS, 4, 4, FIG(BASS, LOW, 1, 0, -.2f, "A....... ........ A....... ....1..."))
RIFF("Boiler Room", BASS, 4, 4, FIG(VINTAGE_BASS, LOW, 1, 0, -.4f, "A.0.,.0. A.0.,.5."))
RIFF("Night Watchman", BASS, 4, 4, TUNE(BASS, 1, 0, -.2f,
    "a1:10! g1:2 a1 c2 | f1:10! e2:2 d2 c2 | c2:8! g2:4 e2:2 d2 | g1:6! d2:2 g2:4 f2:2 b1"))
RIFF("Bread Van", BASS, 4, 4, TUNE(BASS, 1, 0, -.3f,
    "a1:3! a1:1, c2:2 d2 e2:4 g2:2 e2 | f1:3! f1:1, a1:2 c2 d2:4 c2:2 a1 | c2:3! c2:1, e2:2 g2 a2:4 g2:2 e2 | g1:3! g1:1, b1:2 d2 g2:4 d2:2 g1"))
RIFF("Mole Hill", BASS, 4, 4, TUNE(DOUBLE_BASS, 1, 0, -.1f,
    "a1:4! c2 d2 e2 | f1! a1 c2 b1 | c2! d2 e2 a1 | g1! a1 b1 g1:3 g1:1,"))
RIFF("Cold Store", BASS, 4, 4, TUNE(PIANO_FIRM, .9f, 0, .5f,
    "a1+a2:6! a1+a2:2 - a1+a2:4, g1+g2:2 | f1+f2:6! f1+f2:2 - f1+f2:4, a1+a2:2 | c2+c3:6! c2+c3:2 - c2+c3:4, a1+a2:2 | g1+g2:6! g1+g2:2 - g1+g2:4, g1+g2:2"))
RIFF("Snail Trail", BASS, 4, 4, TUNE(VINTAGE_BASS, 1, 0, -.1f,
    "a1:12! e2:4 | f1:12! c2:4 | c2:12! b1:4 | g1:8! d2:4 g1"))
RIFF("Tide Table", BASS, 4, 3, FIG(BASS, LOW, 1, 0, -.2f, "A...1...2... A...1...5..."))
RIFF("Pony Trap", BASS, 4, 3, FIG(DOUBLE_BASS, LOW, 1, 0, -.1f, "A.......1... A.......5..."))
RIFF("Three Wheeler", BASS, 4, 3, FIG(PICK_BASS, LOW, 1, 0, -.3f, "A...a.1.c.1."))
RIFF("Old Pier", BASS, 4, 3, FIG(VINTAGE_BASS, LOW, 1, 0, -.2f, "A.....1...5."))
RIFF("Lead Boots", BASS, 4, 3, FIG(BASS, LOW, 1, 0, -.2f, "A..0....1..."))
RIFF("Swing Door", BASS, 4, 3, FIG(DOUBLE_BASS, LOW, 1, 0, -.1f, "A...4...1... A...1..a5..."))
RIFF("Toffee Tin", BASS, 4, 3, FIG(BASS, LOW, 1, 0, -.2f, "A.1.2.1.4.1."))
RIFF("Ballast", BASS, 4, 3, FIG(PIANO_FIRM, LOW, .8f, 0, .5f, "A.......b..."), FIG(PIANO_FIRM, LOW, .6f, 0, .5f, "2.......,..."))

// --- Chords ----------------------------------------------------------------
RIFF("Front Parlour", CHORDS, 4, 4, FIG(PIANO_FIRM, CHORD, .7f, -.1f, .3f, "#...*.#. ..#.*..."), FIG(PIANO_FIRM, CHORD, .8f, -.3f, 0, "H....... h......."))
RIFF("Square Table", CHORDS, 4, 4, FIG(PIANO_SOFT, CHORD, .8f, 0, 0, "#...*... #...*..."))
RIFF("Broken China", CHORDS, 4, 4, FIG(PIANO_SOFT, CHORD, .8f, .1f, 2, "A.1.2.3. 4.3.2.1."), FIG(PIANO_FIRM, CHORD, .7f, -.3f, 0, "H......."))
RIFF("Attic Window", CHORDS, 4, 4, FIG(PIANO_SOFT, MID, .8f, .15f, 4, "A..2..3. .4..2.3."))
RIFF("Kettle Hymn", CHORDS, 4, 4, FIG(PIANO_FIRM, CHORD, .8f, 0, .5f, "#....... ....*..."), FIG(PIANO_FIRM, CHORD, .8f, .3f, 1, "........ 4...5..."))
RIFF("Stove Top", CHORDS, 4, 4, FIG(PIANO_FIRM, CHORD, .8f, 0, 0, "#,.#,.#, ..#,..*,"))
RIFF("Hay Bale", CHORDS, 4, 4, FIG(STEEL_GUITAR, STRINGS, .9f, 0, 0, "#...#.*. ..*.#.*."))
RIFF("Dirt Track", CHORDS, 4, 4, FIG(STEEL_GUITAR, STRINGS, .9f, 0, 0, "#.#*..#* #.#*..#*"))
RIFF("Camp Stove", CHORDS, 4, 4, FIG(STEEL_GUITAR, STRINGS, .9f, 0, 1, "#....... #.....*."))
RIFF("Fence Wire", CHORDS, 4, 4, FIG(STEEL_GUITAR, WIDE, .9f, 0, 4, "A.2.1.3. 2.4.1.3."))
RIFF("Travis County", CHORDS, 4, 4, FIG(STEEL_GUITAR, WIDE, 1, -.2f, 0, "A...1... 0...1..."), FIG(STEEL_GUITAR, WIDE, .8f, .2f, 3, "..3...4. ..3.4.3."))
RIFF("Rush Mat", CHORDS, 4, 4, FIG(GUITAR, CHORD, .9f, 0, 3, "A.1.2.3. 2.1.2.3."))
RIFF("Lemon Tree", CHORDS, 4, 4, FIG(GUITAR, CHORD, .8f, 0, 0, "#..#..#. ..*.#..."))
RIFF("Quiet Patio", CHORDS, 4, 4, FIG(GUITAR, CHORD, .9f, -.1f, 6, "A..1..2. .3..2.1."))
RIFF("Sun Hat", CHORDS, 4, 4, FIG(GUITAR, CHORD, .8f, 0, 0, "#,..*,#, ..#,*,.."))
RIFF("Lamp Light", CHORDS, 4, 4, FIG(VIBES, MID, .7f, 0, 2, "#....... *......."))
RIFF("Glass Marbles", CHORDS, 4, 4, FIG(VIBES, MID, .9f, 0, 5, "A.2.3.4. 3.2.4.3."))
RIFF("Slow Lift", CHORDS, 4, 4, FIG(VIBES, MID, .8f, 0, 5, "A...1... 2...3..."), FIG(VIBES, MID, .7f, .3f, 4, "........ ....f..."))
RIFF("Wicker Chair", CHORDS, 4, 4, FIG(MARIMBA, CHORD, .9f, 0, 1, "#..*..#. ..#.*..."))
RIFF("Skipping Rope", CHORDS, 4, 4, FIG(MARIMBA, CHORD, .9f, 0, 2, "A.3.2.4. 1.3.2.4."))
RIFF("Pine Floor", CHORDS, 4, 4, FIG(MARIMBA, CHORD, .8f, 0, 1, "A1213121 A1213121"))
RIFF("Village Hall", CHORDS, 4, 4, FIG(ORGAN, CHORD, .8f, 0, -.3f, "#....... #...*..."))
RIFF("Lean-to", CHORDS, 4, 4, FIG(ORGAN, CHORD, .8f, 0, .3f, "#,,#,,#, ,,#,#,,,"))
RIFF("Vestry", CHORDS, 4, 4, FIG(ORGAN, CHORD, .7f, -.2f, -.1f, "#"), FIG(ORGAN, CHORD, .6f, .2f, -.1f, "4.......d...4..."))
RIFF("Patchwork", CHORDS, 4, 4, FIG(PIANO_SOFT, CHORD, .8f, -.2f, .3f, "#.....,. *.....,."), FIG(GUITAR, CHORD, .8f, .25f, 3, ",...2.3. ....4.3."))
RIFF("Two Armchairs", CHORDS, 4, 4, FIG(GUITAR, CHORD, .9f, -.25f, 3, "A...2... 1...2..."), FIG(VIBES, MID, .7f, .25f, 4, "..2...3. ..4...3."))
RIFF("Tea Dance", CHORDS, 4, 3, FIG(PIANO_FIRM, CHORD, .8f, -.3f, 0, "H..........."), FIG(PIANO_SOFT, CHORD, .8f, .1f, 1, ",...#,..#,.."))
RIFF("Lace Curtain", CHORDS, 4, 3, FIG(PIANO_SOFT, CHORD, .8f, 0, 3, "A.1.2.3.2.1."))
RIFF("Barn Dance", CHORDS, 4, 3, FIG(STEEL_GUITAR, STRINGS, .9f, 0, 0, "#...#.*.#.*."))
RIFF("Hammock", CHORDS, 4, 3, FIG(GUITAR, CHORD, .8f, 0, 0, "#.....*.#..."))
RIFF("Blue Vase", CHORDS, 4, 3, FIG(VIBES, MID, .8f, 0, 4, "A.2.3.4.3.2."))
RIFF("Stepladder", CHORDS, 4, 3, FIG(MARIMBA, CHORD, .9f, 0, 2, "A.2.3.4.3.2."))
RIFF("Evensong", CHORDS, 4, 3, FIG(ORGAN, CHORD, .8f, 0, -.3f, "#.......*..."))
RIFF("Milking Stool", CHORDS, 4, 3, FIG(STEEL_GUITAR, WIDE, .9f, 0, 4, "A.2.3.1.3.2."))

// --- Lead ------------------------------------------------------------------
RIFF("Loose Thread", LEAD, 4, 4, TUNE(GUITAR, .9f, .1f, 1.5f,
    "e4:2! g4 a4:4 c5:2 a4 g4:4 | f4:2! a4 c5:4 a4:2 f4 a4:4 | g4:2! c5 e5:4 d5:2 c5 g4:4 | d5:6! c5:2 a4:8"))
RIFF("Window Seat", LEAD, 4, 4, TUNE(PIANO_SOFT, .9f, .1f, .5f,
    "a4:4! c5:2 e5 d5:8 | c5:4! a4:2 c5 a4:8 | g4:4! c5:2 e5 g5:8 | e5:4! d5:2 c5 d5:8"))
RIFF("Paper Plane", LEAD, 4, 4, TUNE(PIANO_SOFT, .9f, .15f, 1,
    "a5:2! g5 e5 g5 e5 d5 c5 d5 | c5! a5 g5 a5 f5 c5 a4 c5 | e5! g5 c6 g5 e5 d5 c5 e5 | d5! g5 a5 g5 d5:8"))
RIFF("Yard Cat", LEAD, 4, 4, TUNE(GUITAR, .9f, .1f, 1,
    "-:2 a4! c5:1 a4 g4:2 e4:4 g4:2 a4 | -:2 a4! c5:1 d5 c5:2 a4:4 f4:4 | -:2 g4! c5:1 d5 e5:2 c5:4 a4:2 g4 | -:2 g4! a4:1 c5 d5:2 a4:4 g4:4"))
RIFF("Tin Whistle Stop", LEAD, 4, 4, TUNE(GLOCKENSPIEL, .9f, .15f, 4,
    "e6:4! a5:2 c6 e6:4 g6 | f6:4! c6:2 a5 c6:8 | g6:4! e6:2 c6 g5:4 c6 | d6:4! a5:2 g5 d6:8"))
RIFF("First Frost", LEAD, 4, 4, TUNE(GLOCKENSPIEL, .9f, .1f, 6,
    "e6:8! c6:4, a5, | c6:8! a5:4, f5, | g6:8! e6:4, c6, | d6:8! g5"))
RIFF("Jam Jar", LEAD, 4, 4, FIG(GLOCKENSPIEL, HIGH, .8f, 0, 4, "F.e.g.e. f.e.d.e."))
RIFF("Coat Hook", LEAD, 4, 4, TUNE(STEEL_GUITAR, .9f, .05f, 1,
    "e4:3! g4:1 a4:4 g4:2 e4 d4:4 | c4:3! d4:1 f4:4 a4:2 g4 f4:4 | g4:3! a4:1 b4:4 g4:2 e4 c4:4 | d4:3! e4:1 g4:4 a4:2 g4 d4:4"))
RIFF("Long Grass", LEAD, 4, 4, TUNE(STEEL_GUITAR, .9f, -.05f, 1,
    "a4:12! g4:2 e4 | a4:12! c4:2 f4 | g4:12! e4:2 g4 | a4:8! g4:4 d4"))
RIFF("Market Square", LEAD, 4, 4, TUNE(MARIMBA, .9f, .1f, 1,
    "a4:2! e5 a5 e5 g5:4 e5 | a4:2! f5 a5 f5 c6:4 a5 | g4:2! e5 g5 e5 c6:4 g5 | g4:2! d5 g5 d5 a5:4 g5"))
RIFF("Beach Hut", LEAD, 4, 4, TUNE(MARIMBA, .9f, 0, 1,
    "e5:3! e5:3, g5:2 a5:4 g5:2 e5 | c5:3! c5:3, f5:2 a5:4 f5:2 c5 | e5:3! e5:3, g5:2 c6:4 g5:2 e5 | d5:3! d5:3, g5:2 a5:4 g5:2 d5"))
RIFF("Woodpecker", LEAD, 4, 4, TUNE(MARIMBA, .9f, .1f, .5f,
    "a5:1! a5 a5 g5 e5:4 -:2 a5:1 g5 e5:2 c5 | a5:1! a5 a5 g5 f5:4 -:2 c5:1 f5 a5:4 | g5:1! g5 g5 a5 g5:4 -:2 e5:1 g5 c6:4 | g5:1! g5 g5 a5 d5:4 -:2 d5:1 g5 a5:4"))
ECHO("Blue Hour", LEAD, 4, 4, .1f, TUNE(VIBES, .9f, 0, 3,
    "e5:10! d5:2 c5 a4 | c5:10! a4:6 | e5:10! g5:2 e5 d5 | d5:8! a4"))
RIFF("Revolving Door", LEAD, 4, 4, TUNE(VIBES, .9f, .1f, 2,
    "a4:2! c5 e5 a5 g5 e5 c5 e5 | a4! c5 f5 a5 f5 c5 a4 c5 | g4! c5 e5 g5 c6 g5 e5 g5 | g4! a4 d5 g5 a5 g5 d5 a4"))
ECHO("Street Lamp", LEAD, 4, 4, .08f, TUNE(VIBES, .9f, .05f, 3,
    "-:4 e5! g5:2 a5:6 | -:4 c5! a5:2 f5:6 | -:4 e5! g5:2 c6:6 | -:4 d5! a5:2 g5:6"))
RIFF("Pen Friend", LEAD, 4, 4, TUNE(PIANO_FIRM, .8f, .1f, .5f,
    "e5:3! d5:1 c5:4 a4 c5 | a5:3! g5:1 f5:4 c5 a4 | g5:3! e5:1 c5:4 e5 g5 | a5:3! g5:1 d5:4 g5:8"), TUNE(PIANO_SOFT, .5f, -.2f, .5f,
    "c5:8 e4 | f4:8 a4 | c5:8 g4 | d5:8 b4"))
RIFF("Coffee Spoon", LEAD, 4, 4, TUNE(PIANO_FIRM, .8f, .1f, 0,
    "a5:2! - e5:1 g5 a5:4 c6:2 a5:4 | a5:2! - f5:1 g5 a5:4 g5:2 f5:4 | g5:2! - e5:1 g5 c6:4 a5:2 g5:4 | g5:2! - d5:1 e5 g5:4 a5:2 d5:4"))
RIFF("Corner Shop", LEAD, 4, 4, TUNE(GUITAR, .9f, 0, 1,
    "a4:2! a4, c5 d5 e5:4 d5:2 c5 | a4:2! a4, c5 f5 e5:4 c5 | g4:2! g4, c5 d5 e5:4 g5 | d5:2! d5, c5 a4 g4:8"))
RIFF("Bicycle Bell", LEAD, 4, 4, TUNE(GLOCKENSPIEL, .8f, .2f, 4,
    "-:4 e6:1! e6 a6:2 - e6:6, | -:4 f6:1! f6 a6:2 - c6:6, | -:4 g6:1! g6 c6:2 - e6:6, | -:4 g6:1! g6 d6:2 - g5:6,"))
RIFF("Sunday Paper", LEAD, 4, 4, TUNE(PIANO_SOFT, .9f, .1f, .5f,
    "c5:6! d5:2 e5:4 a4 | c5:6! d5:2 f5:4 a4 | e5:6! g5:2 e5:4 c5 | d5:6! c5:2 a4:4 g4"))
RIFF("Rain Barrel", LEAD, 4, 4, FIG(MARIMBA, MID, .9f, 0, 1, "D..4..5. .4..3.4. D..4..6. .5..4.3."))
RIFF("Kite Tail", LEAD, 4, 4, TUNE(VIBES, .9f, .1f, 1.5f,
    "a5:3! g5 e5:2 g5:3 e5 d5:2 | c5:3! f5 a5:2 g5:3 f5 c5:2 | e5:3! g5 c6:2 a5:3 g5 e5:2 | d5:3! g5 a5:2 g5:8"))
RIFF("Old Postcard", LEAD, 4, 4, TUNE(GUITAR, .9f, .1f, 1.5f,
    "c5:4! b4:2 a4 e5:8 | c5:4! a4:2 g4 f4:8 | e4:4! g4:2 c5 e5:8 | d5:4! c5:2 b4 g4:8"))
RIFF("Dragonfly", LEAD, 4, 4, TUNE(PIANO_SOFT, .8f, .15f, 1,
    "e5:1! g5 a5 c6 a5:4 e5:1! g5 a5 g5 e5:4 | c5:1! f5 a5 c6 a5:4 f5:1! a5 g5 f5 c5:4 | e5:1! g5 c6 d6 c6:4 g5:1! c6 a5 g5 e5:4 | d5:1! g5 a5 d6 a5:4 g5:1! a5 g5 d5 g5:4"))
RIFF("Ticket Office", LEAD, 4, 4, TUNE(STEEL_GUITAR, .9f, .1f, 1,
    "a3:2! c4 e4 g4 a4:4 e4 | f3:2! a3 c4 f4 a4:4 f4 | c4:2! e4 g4 a4 g4:4 e4 | g3:2! b3 d4 g4 a4:4 g4"))
RIFF("Snow Boots", LEAD, 4, 4, TUNE(MARIMBA, .9f, 0, 1,
    "a4:4! e5:2 e5, d5:4 c5 | f4:4! c5:2 c5, a4:4 c5 | c5:4! g5:2 g5, e5:4 c5 | g4:4! d5:2 d5, a4:4 g4"))
RIFF("Lighthouse", LEAD, 4, 4, TUNE(VIBES, .9f, 0, 3,
    "a5:16! | c6:12! a5:4 | g5:16! | d6:8! a5"))
RIFF("Music Stand", LEAD, 4, 3, TUNE(PIANO_SOFT, .9f, .1f, .5f,
    "e5:6! d5:2 c5:4 | a4:6! c5:2 f5:4 | e5:6! g5:2 c6:4 | a5:6! g5:2 d5:4"))
RIFF("Ribbon", LEAD, 4, 3, TUNE(GUITAR, .9f, .1f, 1.5f,
    "a4:2! c5 e5 d5 c5 a4 | a4! c5 f5 e5 c5 a4 | g4! c5 e5 g5 e5 c5 | g4! b4 d5 g5 d5 b4"))
RIFF("Ice Rink", LEAD, 4, 3, TUNE(GLOCKENSPIEL, .9f, .1f, 4,
    "a5:4! c6 e6 | f6:8! c6:4 | g6:4! e6 c6 | d6:12!"))
ECHO("Gondola", LEAD, 4, 3, .08f, TUNE(VIBES, .9f, 0, 2,
    "e5:8! a5:4 | a5:6! g5:2 f5:4 | e5:8! c5:4 | d5:6! e5:2 g5:4"))
RIFF("Clogs", LEAD, 4, 3, TUNE(MARIMBA, .9f, .1f, .5f,
    "a5:2! a5, e5:4 g5 | a5:2! a5, f5:4 c5 | g5:2! g5, e5:4 c6 | a5:2! a5, g5:4 d5"))
RIFF("Conservatory", LEAD, 4, 3, TUNE(PIANO_FIRM, .8f, .1f, .5f,
    "c5:4! e5 a5 | a5:4! f5 c5 | e5:4! g5 c6 | d6:4! a5 g5"))
RIFF("Lanterns", LEAD, 4, 3, TUNE(STEEL_GUITAR, .9f, 0, 1,
    "e4:3! g4 a4:6 | f4:3! a4 g4:6 | e4:3! g4 b4:2 a4 g4 | d4:3! g4 a4:2 g4 d4"))
RIFF("Merry Widow's Cat", LEAD, 4, 3, TUNE(VIBES, .9f, .1f, 1,
    "a5:4! e5:2 g5 e5 d5 | c5:4! f5:2 a5 f5 c5 | e5:4! g5:2 c6 g5 e5 | d5:4! g5:2 a5 g5 d5"))

// --- Percussion ------------------------------------------------------------
RIFF("Biscuit Tin", PERCUSSION, 2, 4,
    HIT(SHAKE_DOWN, .22f, -.3f, "X.o. x.o. X.o. x.o. X.o. x.o. X.o. x.oo"), HIT(CONGA, .6f, .25f, ".... ..x. ...x X... .... ..x. ...x X.x."),
    HIT(TUMBA, .62f, -.25f, "X... .... ..x. .... X... .... ..x. ...."), HIT(CLAP, .36f, 0, ".... X... .... X... .... X... .... X..."))
RIFF("Rattle Bag", PERCUSSION, 2, 4,
    HIT(CABASA, .26f, .3f, "XoxoXoxoXoxoXoxoXoxoXoxoXoxoXoxo"), HIT(CABASA_ACCENT, .34f, .3f, ".... X... .... X... .... X... .... X..."),
    HIT(CLAVES, .22f, -.4f, "X..X ..X. ..X. X... X..X ..X. ..X. X..."))
RIFF("Fruit Stall", PERCUSSION, 2, 4,
    HIT(COWBELL, .2f, .35f, "X... x... X... x... X... x... X... x.x."), HIT(CONGA, .6f, .2f, ".... x... .... x.x. .... x... .... x.xx"),
    HIT(CONGA_HEEL, .32f, .2f, "x.x. ..x. x.x. .... x.x. ..x. x.x. ...."), HIT(TUMBA, .6f, -.3f, ".... .... ..xx .... .... .... ..xx ...."))
RIFF("Garden Shed", PERCUSSION, 2, 4,
    HIT(CAJON_BASS, .85f, 0, "X... ..x. ..X. .... X... ..x. ..X. ...."), HIT(CAJON_SLAP, .52f, .1f, ".... X... .... X... .... X... .... X..x"),
    HIT(CAJON_SOFT, .3f, .1f, "..xo x.x. xo.x ..xo ..xo x.x. xo.x ..x."))
RIFF("Seed Packet", PERCUSSION, 2, 4,
    HIT(SHAKE_UP, .2f, .3f, "..X. ..X. ..X. ..X. ..X. ..X. ..X. ..X."), HIT(SHAKE_DOWN, .18f, .3f, "X... X... X... X... X... X... X... X..."),
    HIT(TRIANGLE_SHUT, .15f, -.4f, "X.x. ..x. X.x. ..x. X.x. ..x. X.x. ...."), HIT(TRIANGLE, .12f, -.4f, ".... X... .... X... .... X... .... X..."))
RIFF("Stone Path", PERCUSSION, 2, 4,
    HIT(BLOCK_LOW, .46f, -.3f, "X... ..x. ..X. .... X... ..x. ..X. ..x."), HIT(BLOCK_HIGH, .34f, .3f, "..x. X... x..x X... ..x. X... x..x X..x"),
    HIT(CABASA, .18f, 0, "X.o. X.o. X.o. X.o. X.o. X.o. X.o. X.o."))
RIFF("Rum Barrel", PERCUSSION, 2, 4,
    HIT(TIMBALE_HIGH, .5f, .2f, "X..x ..x. .... x.x. X..x ..x. ..x. xxx."), HIT(TIMBALE_LOW, .55f, -.2f, ".... .... X... .... .... .... X... ...x"),
    HIT(COWBELL, .17f, .4f, "X... X... X... X... X... X... X... X..."), HIT(SHAKE_DOWN, .16f, -.4f, "X.x. X.x. X.x. X.x. X.x. X.x. X.x. X.x."))
RIFF("Washing Line", PERCUSSION, 2, 4,
    HIT(TAMBOURINE, .32f, .3f, ".... X... .... X... .... X... .... X..."), HIT(TAMBOURINE, .14f, .3f, "X.x. ..x. X.x. ..x. X.x. ..x. X.x. ..xx"),
    HIT(CAJON_BASS, .8f, 0, "X... .... X... .... X... .... X..x ...."), HIT(CLAP, .32f, -.2f, ".... .... .... X... .... .... .... X..."))
RIFF("Cicadas", PERCUSSION, 2, 4,
    CUT(GUIRO_LONG, .18f, -.2f, 4, "X... .... X... .... X... .... X... ...."), HIT(GUIRO_SHORT, .16f, -.2f, ".... X.x. .... X.x. .... X.x. .... X.xx"),
    HIT(SHAKE_DOWN, .18f, .4f, "X.o. X.o. X.o. X.o. X.o. X.o. X.o. X.o."), HIT(BONGO_HIGH, .42f, .2f, "...x ..x. ...x .... ...x ..x. ...x .x.."))
RIFF("Little Goat", PERCUSSION, 2, 4,
    HIT(AGOGO_LOW, .13f, .3f, "X... .... ..x. .... X... .... ..x. ...."), HIT(AGOGO_HIGH, .11f, .3f, "..x. X.x. .... X.x. ..x. X.x. .... X..."),
    HIT(BONGO_LOW, .5f, -.25f, ".... ..x. .... ..x. .... ..x. .... ..xx"), HIT(BONGO_HIGH, .42f, -.1f, "x.x. .x.. x.x. .x.. x.x. .x.. x.x. ...."))
RIFF("Tin Cup", PERCUSSION, 2, 4,
    HIT(BONGO_HIGH, .5f, .25f, "X.xo X.xo X.xo X.xo X.xo X.xo X.xo X.x."), HIT(BONGO_LOW, .55f, -.25f, ".... ..X. .... ..X. .... ..X. .... ..XX"))
RIFF("Porter", PERCUSSION, 2, 4,
    HIT(TUMBA, .7f, -.2f, "X... .... X..x .... X... .... X..x ..x."), HIT(CONGA, .55f, .2f, "...x x... .... x... ...x x... .... x..x"), HIT(CONGA_HEEL, .3f, .2f, ".xx. ..xx .x.. ..xx .xx. ..xx .x.. ...."))
RIFF("Hand in Hand", PERCUSSION, 2, 4,
    HIT(CLAP, .5f, -.15f, "X..x ..x. ..x. x... X..x ..x. ..x. x..."), HIT(TAMBOURINE, .24f, .35f, "X.x. X.x. X.x. X.x."), HIT(CAJON_BASS, .5f, .05f, "X... X... X... X... X... X... X... X..."))
RIFF("Gate Latch", PERCUSSION, 2, 4,
    HIT(CLAVES, .3f, .3f, "..X. X... X..X ..X. ..X. X... X..X ..X."), HIT(CAJON_SOFT, .46f, -.1f, "X..x ..x. X..x ..x. X..x ..x. X..x ..x."), HIT(SHAKE_DOWN, .17f, -.4f, "X.xo X.xo X.xo X.xo X.xo X.xo X.xo X.xo"))
RIFF("Long Queue", PERCUSSION, 2, 4,
    HIT(CABASA_ACCENT, .34f, .3f, "X... .... .... .... X... .... .... ...."), HIT(TUMBA, .7f, -.1f, ".... .... X... .... .... .... X... ..x."), HIT(TRIANGLE, .14f, .5f, ".... X... .... .... .... X... .... ...."), HIT(SHAKE_DOWN, .16f, -.4f, "X... X... X... X... X... X... X... X..."))
RIFF("Penny Arcade", PERCUSSION, 2, 4,
    HIT(COWBELL, .18f, .3f, "X.x. ..X. x..x ..X. X.x. ..X. x..x X..."), HIT(BLOCK_HIGH, .3f, -.3f, "..x. X... .x.. X... ..x. X... .x.. X.x."), HIT(TIMBALE_LOW, .5f, 0, "X... .... .... ..x. X... .... .... ...."))
RIFF("Apple Crate", PERCUSSION, 2, 4,
    HIT(CAJON_BASS, .85f, 0, "X..x .... X... .... X..x .... X... ..x."), HIT(CAJON_SLAP, .5f, .1f, ".... X... .... X.x. .... X... .... X..."), HIT(TAMBOURINE, .2f, .4f, "..X. ..X. ..X. ..X. ..X. ..X. ..X. ..X."), HIT(CAJON_SOFT, .22f, .15f, ".x.. .x.. .x.. .x.. .x.. .x.. .x.. .x.x"))
RIFF("Deck Chair", PERCUSSION, 2, 4,
    HIT(BONGO_LOW, .55f, -.3f, "X... .... x... .... X... .... x... ...."), HIT(BONGO_HIGH, .44f, .1f, "..x. x.x. ..x. x... ..x. x.x. ..x. x.xx"), HIT(CABASA, .2f, .4f, "X.o. X.o. X.o. X.o. X.o. X.o. X.o. X.o."), HIT(CLAVES, .2f, -.4f, ".... .... .... X... .... .... .... X..."))
RIFF("Typing Pool", PERCUSSION, 2, 4,
    HIT(BLOCK_HIGH, .32f, .35f, "X.xxX.x.X.xxX.x.X.xxX.x.X.xxX..."), HIT(BLOCK_LOW, .36f, -.35f, ".... ...x .... ...x .... ...x .... ..xx"), HIT(TRIANGLE_SHUT, .15f, 0, ".... .... .... .... .... .... .... X..."))
RIFF("Goose Step", PERCUSSION, 2, 4,
    HIT(TIMBALE_HIGH, .45f, .2f, "X... x.x. X... x.x. X... x.x. X.xx x..."), HIT(TUMBA, .66f, -.2f, "X... X... X... X... X... X... X... X..."))
RIFF("Hail on Glass", PERCUSSION, 2, 4,
    HIT(TRIANGLE_SHUT, .18f, .3f, "XoxoXoxoXoxoXoxoXoxoXoxoXoxoXoxo"), HIT(AGOGO_HIGH, .09f, -.3f, ".... ..X. .... .... .... ..X. .... ...."), HIT(CAJON_BASS, .7f, 0, "X... .... ..X. .... X... .... ..X. ...."))
RIFF("Peg Board", PERCUSSION, 2, 4,
    HIT(CONGA, .6f, .25f, "x..x x..x x..x x... x..x x..x x..x x.x."), HIT(TUMBA, .64f, -.25f, ".... .... .... ..X. .... .... .... ...X"), HIT(CLAP, .34f, -.1f, ".... X... .... X... .... X... .... X..."))
RIFF("Broom Handle", PERCUSSION, 2, 4,
    HIT(SHAKE_DOWN, .26f, -.2f, "X..o X..o X..o X..o X..o X..o X..o X..o"), HIT(SHAKE_UP, .22f, .2f, "..X. ..X. ..X. ..X. ..X. ..X. ..X. ..X."), HIT(CAJON_SLAP, .44f, 0, ".... X... .... X... .... X... .... X..."))
RIFF("Merchant", PERCUSSION, 2, 4,
    HIT(AGOGO_HIGH, .11f, .35f, "X.X. ..X. X... X... X.X. ..X. X... X..."), HIT(AGOGO_LOW, .13f, .35f, ".... X... ..X. ..X. .... X... ..X. ..X."), HIT(TUMBA, .68f, -.2f, "X... .... X... .... X... .... X... .x.."), HIT(CABASA, .17f, -.4f, "X.x. X.x. X.x. X.x. X.x. X.x. X.x. X.x."))
RIFF("Firewood", PERCUSSION, 2, 4,
    HIT(CAJON_BASS, .85f, 0, "X... ...x ..X. .... X... ...x ..X. ...."), HIT(BLOCK_LOW, .36f, .3f, ".... X... .... X... .... X... .... X..."), HIT(CONGA_HEEL, .32f, -.2f, "..x. ..x. ..x. ..x. ..x. ..x. ..x. ..x."), HIT(CONGA, .5f, -.2f, ".... .... ...x .... .... .... .... .xxx"))
RIFF("Fan Belt", PERCUSSION, 2, 4,
    HIT(CABASA, .24f, -.3f, "X.xX.xX.xX.xX.x.X.xX.xX.xX.xX.x."), HIT(BONGO_LOW, .52f, .2f, "X... .... X... .... X... .... X... ...."), HIT(BONGO_HIGH, .42f, .3f, ".... X... .... X... .... X... .... X.x."))
RIFF("Toll Bridge", PERCUSSION, 2, 4,
    HIT(COWBELL, .2f, -.3f, "X..X ..X. X..X ..X. X..X ..X. X..X ..X."), HIT(TIMBALE_LOW, .55f, .1f, "X... .... .... .... X... .... .... ..x."), HIT(TIMBALE_HIGH, .46f, .25f, ".... ...x .... x... .... ...x .... x.x."))
RIFF("Dry Leaves", PERCUSSION, 2, 4,
    HIT(CABASA, .22f, .3f, "..X. ..X. ..X. ..X. ..X. ..X. ..X. ..X."), HIT(SHAKE_DOWN, .14f, -.3f, "XoxoXoxoXoxoXoxoXoxoXoxoXoxoXoxo"), HIT(GUIRO_SHORT, .13f, 0, "...X .... ...X .... ...X .... ...X ...."))
RIFF("Skipping Stones", PERCUSSION, 2, 3,
    HIT(BONGO_HIGH, .46f, .25f, ".... x.x. x... .... x.x. x.x."), HIT(BONGO_LOW, .56f, -.25f, "X... .... ..x. X... .... ...."), HIT(SHAKE_DOWN, .2f, .4f, "X.o. X.o. X.o. X.o. X.o. X.o."))
RIFF("Market Scales", PERCUSSION, 2, 3,
    HIT(AGOGO_LOW, .16f, .3f, "X... .... .... X... .... ...."), HIT(AGOGO_HIGH, .11f, .3f, ".... X... X... .... X.x. X..."), HIT(TUMBA, .5f, 0, "X... .... ..x. X... .... ...."), HIT(CABASA, .26f, -.4f, "X.x. X.x. X.x. X.x. X.x. X.x."))
RIFF("Peppercorns", PERCUSSION, 2, 3,
    HIT(CABASA, .24f, .3f, "XoxoXoxoXoxoXoxoXoxoXoxo"), HIT(CLAVES, .22f, -.35f, "X... ..X. .... X... ..X. ...."), HIT(TUMBA, .64f, 0, "X... .... .... X... .... ..x."))
RIFF("Stirrup", PERCUSSION, 2, 3,
    HIT(TUMBA, .7f, -.2f, "X... .... .... X... .... ...."), HIT(CONGA, .56f, .2f, ".... x... x.x. .... x... x..."), HIT(CONGA_HEEL, .3f, .2f, "..x. ..x. .... ..x. ..x. ...."), HIT(TRIANGLE_SHUT, .14f, .5f, "..X. ..X. ..X. ..X. ..X. ..X."))
RIFF("Round Table", PERCUSSION, 2, 3,
    HIT(CLAP, .46f, -.1f, ".... X... X... .... X... X..."), HIT(CAJON_BASS, .85f, 0, "X... .... .... X..x .... ...."), HIT(TAMBOURINE, .2f, .4f, "X.x. X.x. X.x. X.x. X.x. X.x."))
RIFF("Crickets", PERCUSSION, 2, 3,
    CUT(GUIRO_LONG, .18f, -.2f, 3, "X... .... .... X... .... ...."), HIT(GUIRO_SHORT, .15f, -.2f, ".... X... X.x. .... X... X..."), HIT(SHAKE_DOWN, .18f, .3f, "X.o. X.o. X.o. X.o. X.o. X.o."))
RIFF("Coin Toss", PERCUSSION, 2, 3,
    HIT(TRIANGLE, .13f, .3f, "X... .... .... .... .... ...."), HIT(TRIANGLE_SHUT, .17f, .3f, ".... X.x. X.x. X.x. X.x. X..."), HIT(BLOCK_LOW, .44f, -.3f, "X... .... ..x. X... .... ...."))
RIFF("Hoop", PERCUSSION, 2, 3,
    HIT(TIMBALE_HIGH, .46f, .2f, "X..x ..x. x... X..x ..x. x.x."), HIT(TIMBALE_LOW, .54f, -.2f, ".... .... ..X. .... .... ...."), HIT(COWBELL, .16f, .4f, "X... X... X... X... X... X..."))
RIFF("Woodpile", PERCUSSION, 2, 3,
    HIT(CAJON_BASS, .85f, 0, "X..x .... .... X... ..x. ...."), HIT(CAJON_SLAP, .5f, .1f, ".... .... X... .... .... X..."), HIT(CAJON_SOFT, .28f, .1f, "..x. x.x. ..x. ..x. x... ..xx"), HIT(BLOCK_HIGH, .24f, -.35f, ".... X... .... .... X... ...."))

// --- Strings ---------------------------------------------------------------
RIFF("Velvet Rope", STRINGS, 4, 4, TUNE(STRINGS, .7f, .1f, -.1f, "c4+e4+a4:16 | c4+f4+a4 | c4+e4+g4 | b3+d4+g4"), TUNE(CELLO, .7f, -.3f, -.1f, "a2:16 | f2 | c3 | g2"))
RIFF("Rosin", STRINGS, 4, 4, FIG(CELLO, WIDE, .9f, -.1f, -.3f, "A.1.2.1. 3.1.2.1."))
RIFF("Motor Yacht", STRINGS, 4, 4, FIG(STRINGS, CHORD, .8f, 0, -.1f, "#,*,#,*, #,*,#,*,"), FIG(CELLO, WIDE, .8f, -.3f, -.3f, "A...a... 0...a..."))
RIFF("Evening Star", STRINGS, 4, 4, TUNE(VIOLIN, .85f, .15f, -.1f, "e5:8! a5:4 g5 | f5:8! c5:4 a4 | g5:8! e5:4 c5 | d5:12! b4:4"))
ECHO("Swallows", STRINGS, 4, 4, .07f, TUNE(VIOLIN, .85f, .15f, -.2f, "a5:3! g5:1 e5:4 c5:2 d5 e5:4 | a5:3! g5:1 f5:4 c5:2 f5 a5:4 | g5:3! e5:1 c5:4 e5:2 g5 e5:4 | d5:3! e5:1 g5:4 a5:2 g5 d5:4"))
RIFF("Village Fiddle", STRINGS, 4, 4, TUNE(VIOLIN, .85f, .1f, -.3f,
    "a4:2! c5 e5 c5 d5 c5 a4 g4 | a4! c5 f5 c5 a4 c5 a4 f4 | g4! c5 e5 g5 e5 d5 c5 e5 | d5! b4 g4 b4 d5 e5 d5 b4"))
RIFF("Fiddler's Gate", STRINGS, 4, 4, TUNE(VIOLIN, .85f, .1f, -.3f,
    "e5:1! e5 e5:2 d5 c5 a4:4 c5:2 d5 | c5:1! c5 c5:2 a4 f4 a4:4 c5 | e5:1! e5 e5:2 g5 e5 c5:4 e5 | d5:1! d5 d5:2 b4 g4 a4:4 b4"))
RIFF("Deep Pockets", STRINGS, 4, 4, TUNE(CELLO, .9f, 0, -.1f, "a2:12! b2:2 c3 | f2:12! g2:2 a2 | c3:12! b2:2 a2 | g2:12! g2:4,"))
RIFF("Long Letter", STRINGS, 4, 4, TUNE(CELLO, .85f, 0, -.1f, "e4:6! d4:2 c4:4 a3 | a3:6! c4:2 f4:8 | g4:6! e4:2 c4:4 g3 | b3:6! d4:2 g4:8"))
RIFF("Low Tide", STRINGS, 4, 4, TUNE(CELLO, .85f, -.1f, -.1f, "a3:8! g3:4 e3 | f3:8! a3:4 c4 | e3:8! g3:4 c4 | d4:8! b3:4 g3"))
RIFF("Gate Post", STRINGS, 4, 4, FIG(CELLO_PLUCKED, WIDE, 1, -.1f, 2, "A..1..2. ..1.0.b."))
RIFF("Raindrops", STRINGS, 4, 4, FIG(VIOLIN_PLUCKED, MID, .9f, .15f, 1.5f, "D.4.3.2. 3.4.5.4."))
RIFF("Mousetrap", STRINGS, 4, 4, FIG(STRINGS_PLUCKED, CHORD, .8f, .1f, 1, ",.#,..#, ..#,*,.."), FIG(CELLO_PLUCKED, WIDE, 1, -.25f, 2, "A...1... 0...1..."))
RIFF("Button Box", STRINGS, 4, 4, FIG(STRINGS_PLUCKED, WIDE, .9f, 0, 1.5f, "A.3.1.4. 2.3.1.5."))
RIFF("Hedgehog", STRINGS, 4, 4, FIG(STRINGS_PLUCKED, WIDE, .9f, 0, 1, "A..2..3. 4,a,..1."))
RIFF("Overcoat", STRINGS, 4, 4, FIG(DOUBLE_BASS, LOW, 1, -.1f, 0, "A...1..0 C...1..."), FIG(STRINGS_PLUCKED, CHORD, .6f, .2f, 1, ",...#... ,...*..."))
RIFF("Glass Harp", STRINGS, 4, 4, FIG(HARP, MID, .9f, 0, 6, "A.2.4.6. 5.3.4.2."))
RIFF("Feather Bed", STRINGS, 4, 4, FIG(HARP, CHORD, .8f, 0, 6, "#....... ..4.5.6."))
RIFF("Spiral Stair", STRINGS, 4, 4, FIG(HARP, MID, .8f, 0, 5, "A1234565 d3212345"))
RIFF("Lily Pond", STRINGS, 4, 4, TUNE(HARP, .9f, .1f, 4, "e5:4! a5:2 g5 e5:4 c5 | f5:4! a5:2 g5 f5:4 c5 | g5:4! c6:2 a5 g5:4 e5 | d5:4! g5:2 a5 d5:8"), TUNE(HARP, .6f, -.25f, 4, "a3:8 e4 | f3 c4 | g3 e4 | g3 d4"))
RIFF("Lullaby Box", STRINGS, 4, 4, TUNE(HARP, .9f, .1f, 4, "c5:3! d5:1 e5:4 a4:8 | a4:3! c5:1 f5:4 c5:8 | c5:3! e5:1 g5:4 e5:8 | b4:3! d5:1 g5:4 d5:8"))
RIFF("String Vest", STRINGS, 4, 4, FIG(STRINGS, CHORD, .8f, 0, .5f, "#,..*.#, ..#,*..."))
RIFF("Four Candles", STRINGS, 4, 4, TUNE(STRINGS, .6f, .25f, -.1f, "a4:8! c5 | c5:8! a4 | g4:8! c5 | d5:8! b4"), TUNE(STRINGS, .6f, 0, -.1f, "e4:16 | f4 | e4 | d4"), TUNE(CELLO, .7f, -.3f, -.1f, "a2:8 c3 | f2 a2 | c3 e3 | g2 b2"))
RIFF("Duet for Two", STRINGS, 4, 4, TUNE(VIOLIN, .8f, .25f, -.1f, "a4:4! c5 e5:8 | c5:4! a4 f5:8 | e5:4! g5 e5:8 | d5:4! b4 g4:8"), TUNE(CELLO, .75f, -.25f, -.1f, "a3:8 c4:4 b3 | a3:8 c4:4 a3 | g3:8 c4:4 e4 | d4:8 b3:4 g3"))
RIFF("Storm Door", STRINGS, 4, 4, FIG(CELLO, WIDE, .8f, -.1f, -.5f, "A.0.0.0. A.0.0.0."), FIG(STRINGS, WIDE, .6f, .2f, -.5f, "D.3.3.3. E.4.3.3."))
RIFF("Coat Tails", STRINGS, 4, 4, FIG(DOUBLE_BASS, LOW, 1, 0, 0, "A..0..1. ..2.1.f."))
RIFF("Spider Silk", STRINGS, 4, 4, FIG(VIOLIN_PLUCKED, MID, .8f, .2f, 1, "D,3,,4,, 5,,4,3,,"), FIG(HARP, MID, .7f, -.2f, 6, "A....... 2......."))
RIFF("Winter Sun", STRINGS, 4, 4, TUNE(STRINGS, .8f, .1f, -.1f, "a4:12 e5:4 | c5:12 a4:4 | g4:12 e5:4 | d5:12 b4:4"), TUNE(CELLO, .6f, -.3f, -.1f, "a2+e3:16 | f2+c3 | c3+g3 | g2+d3"))
RIFF("Slow Skater", STRINGS, 4, 3, TUNE(VIOLIN, .85f, .15f, -.1f, "e5:8! c5:4 | a4:8! f5:4 | g5:8! e5:4 | d5:12!"))
RIFF("Garden Dance", STRINGS, 4, 3, TUNE(VIOLIN, .85f, .1f, -.3f, "a4:2! c5 e5:4 c5 | f5:2! e5 c5:4 a4 | g4:2! c5 e5:4 g5 | g5:2! d5 b4:4 g4"))
RIFF("Oak Chest", STRINGS, 4, 3, TUNE(CELLO, .9f, 0, -.1f, "a2:8! e3:4 | f2:8! c3:4 | c3:8! g3:4 | g2:8! d3:4"))
RIFF("Snuff Box", STRINGS, 4, 3, FIG(CELLO_PLUCKED, WIDE, 1, -.25f, 1.5f, "A..........."), FIG(STRINGS_PLUCKED, CHORD, .7f, .15f, 1, ",...#...*..."))
RIFF("Dew Drops", STRINGS, 4, 3, FIG(HARP, MID, .9f, 0, 5, "A.2.3.5.4.3."))
RIFF("Mantelpiece", STRINGS, 4, 3, TUNE(HARP, .9f, .1f, 4, "a4:4! c5 e5 | f5:6! e5:2 c5:4 | g5:4! e5 c5 | d5:8! b4:4"), TUNE(HARP, .6f, -.25f, 4, "a3:12 | f3 | g3 | g3"))
RIFF("Long Gallery", STRINGS, 4, 3, TUNE(STRINGS, .7f, .1f, -.1f, "c4+e4+a4:12 | c4+f4+a4 | c4+e4+g4 | b3+d4+g4"), TUNE(CELLO, .7f, -.3f, -.1f, "a2:12 | f2 | c3 | g2"))
RIFF("Knotted String", STRINGS, 4, 3, FIG(STRINGS_PLUCKED, WIDE, .9f, 0, 1.5f, "A.2.3.1.3.4."))

// --- Winds -----------------------------------------------------------------
RIFF("Wren", WINDS, 4, 4, TUNE(FLUTE, .8f, .15f, -.2f, "e5:1! g5 e5:2 c5:4 a4 c5:2 d5 | c5:1! f5 c5:2 a4:4 c5 f5 | e5:1! g5 e5:2 c5:4 g4 c5:2 e5 | d5:1! g5 d5:2 b4:4 g4:8"))
ECHO("Open Field", WINDS, 4, 4, .08f, TUNE(FLUTE, .8f, .1f, -.1f, "a4:8! e5 | f5:10! c5:6 | e5:8! g5 | d5:12! b4:4"))
RIFF("Cloud Cover", WINDS, 4, 4, TUNE(FLUTE, .8f, .1f, -.1f, "c5:6! d5:2 e5:8 | a4:6! c5:2 f5:8 | g5:6! e5:2 c5:8 | b4:6! d5:2 g5:8"))
RIFF("Penny Steps", WINDS, 4, 4, TUNE(FLUTE, .8f, .1f, -.4f, "a4:2! - c5 - e5 d5 c5 a4 | c5! - f5 - e5 c5 a4 c5 | g4! - c5 - e5 g5 e5 c5 | b4! - d5 - g5 d5 b4 g4"))
RIFF("Hedge Row", WINDS, 4, 4, FIG(FLUTE, MID, .8f, .1f, -.3f, "D.4.5.4. 3.4.5.3. D.4.3.4. 5.4.3.4."))
RIFF("Brown Jug", WINDS, 4, 4, TUNE(CLARINET, .85f, -.1f, -.2f, "a3:3! c4:1 e4:4 d4:2 c4 a3:4 | f3:3! a3:1 c4:4 a3:2 c4 f4:4 | e4:3! g4:1 e4:4 c4:2 d4 e4:4 | d4:3! b3:1 g3:4 b3:2 d4 g4:4"))
RIFF("Blue Smoke", WINDS, 4, 4, TUNE(CLARINET, .85f, -.1f, -.1f, "e4:10! d4:2 c4 a3 | c4:10! a3:2 f3:4 | g4:10! e4:2 c4:4 | d4:8! b3:4 g3"))
RIFF("Ink Well", WINDS, 4, 4, FIG(CLARINET, CHORD, .8f, -.1f, -.3f, "A.1.2.1. 3.2.1.2."))
RIFF("Jug Band Man", WINDS, 4, 4, TUNE(CLARINET, .85f, 0, -.3f, "a4:1! g4 e4:2 - e4:1 g4 a4:2 - c5 a4 | a4:1! g4 f4:2 - c4:1 f4 a4:2 - g4 f4 | g4:1! e4 c4:2 - e4:1 g4 c5:2 - b4 g4 | g4:1! d4 b3:2 - d4:1 g4 b4:2 - a4 g4"))
RIFF("Shepherd", WINDS, 4, 4, TUNE(OBOE, .8f, .1f, -.1f, "e5:8! d5:2 c5 a4:4 | c5:8! a4:2 c5 f5:4 | e5:8! d5:2 c5 g4:4 | b4:6! d5:2 b4:4 g4"))
RIFF("Reed Bed", WINDS, 4, 4, TUNE(OBOE, .8f, .1f, -.1f, "a4:12! c5:4 | a4:12! f4:4 | g4:12! c5:4 | b4:12! d5:4"))
RIFF("Wax Seal", WINDS, 4, 4, TUNE(OBOE, .8f, .05f, -.2f, "a4:2! b4 c5:4 b4:2 a4 e4:4 | f4:2! g4 a4:4 c5:2 a4 f4:4 | g4:2! a4 c5:4 e5:2 d5 c5:4 | b4:2! a4 g4:4 a4:2 b4 d5:4"))
RIFF("Tortoise", WINDS, 4, 4, TUNE(BASSOON, 1, -.1f, 0, "a2:4! e3 a3 e3 | f2! c3 f3 c3 | c3! g3 c4 g3 | g2! d3 g3 b2"))
RIFF("Grumble", WINDS, 4, 4, TUNE(BASSOON, 1, -.1f, 0, "a2:3! a2:1, c3:2 d3 e3:4 c3 | f2:3! f2:1, a2:2 b2 c3:4 a2 | c3:3! c3:1, d3:2 e3 g3:4 e3 | g2:3! g2:1, a2:2 b2 d3:4 b2"))
RIFF("Woolly Jumper", WINDS, 4, 4, TUNE(BASSOON, 1, -.1f, 0, "a3:2! e3 c3 e3 a3 g3 e3 c3 | f3! c3 a2 c3 f3 g3 a3 f3 | g3! e3 c3 e3 g3 a3 g3 e3 | d3! b2 g2 b2 d3 g3 f3 d3"))
RIFF("Dockside", WINDS, 4, 4, TUNE(HARMONICA, .85f, .05f, -.2f, "e5:4! d5:2 c5 a4:8 | c5:4! a4:2 g4 f4:8 | e5:4! g5:2 e5 c5:8 | d5:4! b4:2 a4 g4:8"))
RIFF("Empty Platform", WINDS, 4, 4, TUNE(HARMONICA, .8f, 0, -.1f, "a4+c5:12! -:4 | a4+c5:12! -:4 | g4+c5:12! -:4 | g4+b4:12! -:4"))
RIFF("Campfire Coals", WINDS, 4, 4, TUNE(HARMONICA, .85f, .05f, -.2f, "a4:2! c5 d5 e5:6 d5:2 c5 | a4:2! c5 d5 f5:6 d5:2 c5 | g4:2! c5 d5 e5:6 g5:2 e5 | g4:2! a4 b4 d5:6 b4:2 g4"))
RIFF("Shuffle Home", WINDS, 4, 4, FIG(HARMONICA, MID, .8f, 0, .2f, "#,,*#,,* #,,*#,,*"))
RIFF("Two Herons", WINDS, 4, 4, TUNE(FLUTE, .75f, .25f, -.1f, "e5:8! c5 | f5:8! a4 | g5:8! e5 | d5:8! g5"), TUNE(OBOE, .6f, -.25f, -.1f, "c5:8 a4 | a4 f4 | e5 c5 | b4 d5"))
RIFF("Blackbird Pie", WINDS, 4, 4, TUNE(FLUTE, .8f, .25f, -.3f, "a4:2! c5 e5:4 -:8 | c5:2! f5 c5:4 -:8 | e5:2! g5 e5:4 -:8 | d5:2! g5 d5:4 -:8"), TUNE(CLARINET, .8f, -.25f, -.3f, "-:8 e4:2! c4 a3:4 | -:8 a3:2! c4 f3:4 | -:8 e4:2! c4 g3:4 | -:8 d4:2! b3 g3:4"))
RIFF("Town Band", WINDS, 4, 4, FIG(BASSOON, WIDE, 1, -.25f, 0, "A...1... 0...1..."), FIG(CLARINET, CHORD, .7f, .1f, .5f, ",...1,.. ,...1,.."), FIG(OBOE, CHORD, .5f, .2f, .5f, ",...3,.. ,...3,.."))
RIFF("Cathedral Pigeons", WINDS, 4, 4, TUNE(FLUTE, .55f, .3f, -.1f, "a4:16 | c5 | c5 | b4"), TUNE(OBOE, .45f, .1f, -.1f, "e4:16 | a4 | g4 | g4"), TUNE(CLARINET, .6f, -.15f, -.1f, "c4:16 | f4 | e4 | d4"))
RIFF("Marsh Light", WINDS, 4, 4, TUNE(CLARINET, .75f, -.15f, -.1f, "a3:16! | f3 | g3 | g3"), TUNE(FLUTE, .7f, .2f, -.1f, "-:8 e5:4 c5 | -:8 f5:4 c5 | -:8 g5:4 e5 | -:8 d5:4 b4"))
RIFF("Duckboards", WINDS, 4, 4, TUNE(OBOE, .7f, .1f, -.5f, "a4:2! a4, -:4 c5:2! c5, -:4 | a4:2! a4, -:4 f4:2! f4, -:4 | c5:2! c5, -:4 e5:2! e5, -:4 | b4:2! b4, -:4 d5:2! d5, -:4"), TUNE(BASSOON, 1, -.2f, 0, "-:4 a2:4 - e3 | - f2 - c3 | - c3 - g3 | - g2 - d3"))
RIFF("Steam Whistle", WINDS, 4, 4, FIG(HARMONICA, MID, .7f, .05f, -.2f, "#......., ....*.,"))
RIFF("Lark Rise", WINDS, 4, 4, TUNE(FLUTE, .8f, .1f, -.2f, "a4:1! c5 d5 e5 g5:4 e5:2 d5 c5:4 | a4:1! c5 d5 f5 e5:4 c5:2 a4 c5:4 | g4:1! c5 d5 e5 g5:4 e5:2 c5 e5:4 | g4:1! b4 d5 e5 g5:4 e5:2 d5 b4:4"))
RIFF("Old Overcoat", WINDS, 4, 4, TUNE(CLARINET, .75f, .15f, -.1f, "c4:8! e4 | a3! c4 | e4! g4 | d4! b3"), TUNE(BASSOON, .9f, -.15f, 0, "a2:4 a2, e3 e3, | f2 f2, c3 c3, | c3 c3, g3 g3, | g2 g2, d3 d3,"))
RIFF("Skylark", WINDS, 4, 3, TUNE(FLUTE, .8f, .1f, -.1f, "e5:6! g5:2 e5:4 | f5:6! e5:2 c5:4 | e5:6! d5:2 c5:4 | d5:8! b4:4"))
RIFF("Village Green", WINDS, 4, 3, TUNE(CLARINET, .85f, -.1f, -.2f, "a3:4! c4 e4 | f4:4! c4 a3 | e4:4! g4 e4 | d4:4! b3 g3"))
RIFF("Grandfather", WINDS, 4, 3, TUNE(BASSOON, 1, -.1f, 0, "a2:4! e3 c3 | f2! c3 a2 | c3! g3 e3 | g2! d3 b2"))
RIFF("Pan Pipe Dream", WINDS, 4, 3, FIG(FLUTE, MID, .8f, .1f, -.3f, "D.4.5.4.3.4."))
RIFF("Hazel Wood", WINDS, 4, 3, TUNE(OBOE, .8f, .1f, -.1f, "a4:8! c5:4 | a4:8! f4:4 | c5:8! e5:4 | b4:8! d5:4"))
RIFF("Ferry Boat", WINDS, 4, 3, TUNE(HARMONICA, .85f, .05f, -.2f, "a4:4! e5 c5 | c5:8! a4:4 | g4:4! e5 c5 | b4:8! g4:4"))
RIFF("Seaside Organ", WINDS, 4, 3, FIG(HARMONICA, MID, .7f, 0, -.4f, "#.......*,,,"))
RIFF("Three Ducks", WINDS, 4, 3, TUNE(FLUTE, .7f, .3f, -.1f, "a4:12 | c5 | e5 | d5"), TUNE(OBOE, .5f, 0, -.1f, "-:4 e4:8 | -:4 a4:8 | -:4 c5:8 | -:4 b4:8"), TUNE(CLARINET, .7f, -.3f, -.1f, "-:8 c4:4 | -:8 f4:4 | -:8 g4:4 | -:8 g4:4"))
RIFF("Wellingtons", WINDS, 4, 3, TUNE(BASSOON, 1, -.2f, 0, "a2:4! -:8 | f2:4! -:8 | c3:4! -:8 | g2:4! -:8"), TUNE(CLARINET, .8f, .15f, -.4f, "-:4 e4:2 c4 e4:4 | -:4 f4:2 c4 a3:4 | -:4 g4:2 e4 c4:4 | -:4 g4:2 d4 b3:4"))

// --- World -----------------------------------------------------------------
RIFF("Reed Mat", WORLD, 4, 4, FIG(THUMB_PIANO, CHORD, .9f, 0, 4, "A.2.1.3. 2.4.1.3."))
RIFF("Calabash", WORLD, 4, 4, FIG(THUMB_PIANO, CHORD, .9f, 0, 4, "A..2..3. .1..2.4."))
RIFF("Red Dust", WORLD, 4, 4, FIG(THUMB_PIANO, MID, .8f, .3f, 3, "D.3.2.4. 3.2.4.3."), FIG(THUMB_PIANO, CHORD, .8f, -.3f, 4, ".0...1.. .0...2.."))
RIFF("Long Rains", WORLD, 4, 4, TUNE(THUMB_PIANO, .9f, 0, 4, "a4:3! e5:1 c5:2 a4 e4:4 g4 | f4:3! c5:1 a4:2 f4 c4:4 f4 | g4:3! e5:1 c5:2 g4 e4:4 g4 | g4:3! d5:1 b4:2 g4 d4:4 g4"))
RIFF("Goat Bells", WORLD, 4, 4, FIG(THUMB_PIANO, MID, .9f, .1f, 3, "D,4,.3.4 ,3.2.3.."), HIT(SHAKE_DOWN, .14f, -.4f, "X.o. X.o. X.o. X.o."))
RIFF("Baobab", WORLD, 4, 4, FIG(BALAFON, MID, .9f, 0, 1, "A.3.2.4. 3.2.3.5."))
RIFF("Drum Maker", WORLD, 4, 4, FIG(BALAFON, MID, .9f, -.2f, 1, "A..3..2. .4..3.2."), FIG(BALAFON, MID, .6f, .3f, 1, ".4...5.. .4...5.."))
RIFF("Hot Tin", WORLD, 4, 4, TUNE(BALAFON, .9f, .1f, .5f, "a5:2! e5 g5 e5 a5:1 a5 g5:2 e5 c5 | a5:2! f5 c5 f5 a5:1 a5 g5:2 f5 c5 | g5:2! e5 c5 e5 g5:1 g5 a5:2 g5 e5 | g5:2! d5 b4 d5 g5:1 g5 a5:2 g5 d5"))
RIFF("Village Well", WORLD, 4, 4, TUNE(BALAFON, .9f, 0, .5f, "a4:3! c5 e5:2 d5:4 c5 | a4:3! c5 f5:2 e5:4 c5 | g4:3! c5 e5:2 g5:4 e5 | g4:3! b4 d5:2 g5:4 d5"))
RIFF("Wooden Fish", WORLD, 4, 4, FIG(BALAFON, MID, .9f, 0, 1, "D33.4.3. D33.5.4."), HIT(LOG_LOW, .5f, -.3f, "X... .... X... ...."))
RIFF("Jade Steps", WORLD, 4, 4, FIG(ZITHER, CHORD, .9f, 0, 5, "A.2.3.4. 5.4.3.2."))
ECHO("Lotus Pond", WORLD, 4, 4, .1f, TUNE(ZITHER, .9f, .1f, 4, "a4:4! c5:2 d5 e5:8 | c5:4! a4:2 g4 a4:8 | g4:4! c5:2 d5 g5:8 | e5:4! d5:2 c5 d5:8"))
RIFF("Moon Gate", WORLD, 4, 4, TUNE(ZITHER, .9f, .1f, 4, "e5:2! d5 c5 a4 c5:8 | c5:2! a4 g4 f4 a4:8 | e5:2! g5 a5 g5 e5:8 | d5:2! c5 a4 g4 a4:8"), TUNE(ZITHER, .6f, -.3f, 4, "a3:16 | f3 | g3 | g3"))
RIFF("Paper Lantern", WORLD, 4, 4, FIG(ZITHER, CHORD, .9f, 0, 5, "A..2..4. ..5.4.2."))
RIFF("Rice Terraces", WORLD, 4, 4, FIG(ZITHER, CHORD, .8f, 0, 3, "A.345.43 A.345.43"))
RIFF("Sweeping Sand", WORLD, 4, 4, FIG(ZITHER, CHORD, .8f, 0, 4, "0123456. ....5.4."))
RIFF("Camel Train", WORLD, 2, 4,
    HIT(DARBUKA_DOUM, .9f, 0, "X... .... X... .... X... .... X... ..x."), HIT(DARBUKA_TEK, .5f, .2f, "...x ..X. .... X... ...x ..X. .... X..."), HIT(DARBUKA_KA, .28f, -.2f, ".x.. x... .x.x ..x. .x.. x... .x.x ...x"))
RIFF("Spice Road", WORLD, 2, 4,
    HIT(DARBUKA_DOUM, .9f, 0, "X... ..X. .... .... X... ..X. .... ...."), HIT(DARBUKA_TEK, .5f, .2f, "..X. .... X... X... ..X. .... X... X.x."), HIT(DARBUKA_KA, .26f, -.2f, ".... x..x ..xx ..xx .... x..x ..xx ...x"), HIT(TAMBOURINE, .18f, .5f, "X.x. X.x. X.x. X.x. X.x. X.x. X.x. X.x."))
RIFF("Tent Poles", WORLD, 2, 4,
    HIT(DARBUKA_DOUM, .9f, 0, "X..X ..X. X... .... X..X ..X. X... ...."), HIT(DARBUKA_TEK, .52f, .2f, ".... .... .... X... .... .... .... X.xx"), HIT(CLAP, .32f, -.3f, ".... X... .... X... .... X... .... X..."))
RIFF("Hill Drum", WORLD, 2, 4,
    HIT(FRAME_LOW, .95f, -.1f, "X... .... X..x .... X... .... X..x ...."), HIT(FRAME_HIGH, .5f, .2f, ".... X... .... X... .... X... .... X..x"), HIT(FRAME_SHUT, .36f, .2f, "..x. ..x. ..x. ..x. ..x. ..x. ..x. ..x."))
RIFF("Slow Procession", WORLD, 2, 4,
    HIT(FRAME_LOW, .95f, 0, "X... .... .... .... X... .... ..x. ...."), HIT(FRAME_HIGH, .46f, .25f, ".... .... X... .... .... .... X... ...."), HIT(DARBUKA_KA, .24f, -.25f, ".... x.x. .... x.x. .... x.x. .... x.xx"), HIT(AGOGO_LOW, .1f, .4f, "X... .... .... .... .... .... .... ...."))
RIFF("Talking Logs", WORLD, 2, 4,
    HIT(LOG_HIGH, .7f, .25f, "x.xx ..x. x.x. .... x.xx ..x. x... x.x."), HIT(LOG_LOW, .75f, -.25f, ".... X... ...X ..X. .... X... ...X ...."))
RIFF("Canoe", WORLD, 2, 4,
    HIT(LOG_LOW, .8f, -.2f, "X... ..x. X... ..x. X... ..x. X... ..x."), HIT(LOG_HIGH, .55f, .3f, "...x x... ...x x... ...x x... ...x x.x."), HIT(SHAKE_DOWN, .18f, .4f, "X.x. X.x. X.x. X.x. X.x. X.x. X.x. X.x."))
RIFF("Harvest Ring", WORLD, 2, 4,
    HIT(LOG_HIGH, .6f, .3f, "X..x ..x. ..x. x... X..x ..x. ..x. x..."), HIT(TUMBA, .7f, -.2f, "X... .... X... .... X... .... X... .x.."), HIT(AGOGO_HIGH, .1f, .4f, "X.x. X... X.x. X... X.x. X... X.x. X..."), HIT(CABASA, .17f, -.4f, "XoxoXoxoXoxoXoxoXoxoXoxoXoxoXoxo"))
RIFF("Courtyard", WORLD, 4, 4, TUNE(ZITHER, .9f, .15f, 3, "a4:3! g4:1 a4:2 c5 a4:8 | f4:3! a4:1 c5:2 d5 c5:8 | e5:3! d5:1 c5:2 g4 c5:8 | d5:3! c5:1 a4:2 g4 a4:8"), HIT(FRAME_LOW, .6f, -.2f, "X... .... ..x. ...."), HIT(FRAME_SHUT, .26f, -.2f, ".... X... .... X..."))
RIFF("Dusty Courier", WORLD, 4, 4, FIG(THUMB_PIANO, CHORD, .9f, .1f, 4, "A.2.3.2. 4.3.2.1."), HIT(DARBUKA_DOUM, .5f, -.2f, "X... .... ..X. ...."), HIT(DARBUKA_KA, .2f, -.2f, "..x. x.x. .... x.x."))
RIFF("River Crossing", WORLD, 4, 4, FIG(BALAFON, MID, .8f, .25f, 1, ",.3...4. ..3...5."), FIG(THUMB_PIANO, CHORD, .9f, -.2f, 4, "A...2... 1...2..."))
RIFF("Night Camp", WORLD, 4, 4, FIG(ZITHER, CHORD, .9f, -.1f, 6, "A...2... 3...4..."), FIG(THUMB_PIANO, MID, .6f, .3f, 3, "..3...4. ..5...4."))
RIFF("Silver Reeds", WORLD, 4, 3, FIG(ZITHER, CHORD, .9f, 0, 5, "A.2.3.5.4.3."))
RIFF("Tea House", WORLD, 4, 3, TUNE(ZITHER, .9f, .1f, 4, "a4:4! c5 d5 | c5:8! a4:4 | g4:4! c5 e5 | d5:12!"), TUNE(ZITHER, .6f, -.3f, 4, "a3:12 | f3 | g3 | g3"))
RIFF("Ostrich", WORLD, 4, 3, FIG(BALAFON, MID, .9f, 0, 1, "A..3..2..4.."))
RIFF("Clay Oven", WORLD, 4, 3, TUNE(BALAFON, .9f, .1f, .5f, "a5:2! g5 e5:4 c5 | a5:2! g5 f5:4 c5 | g5:2! a5 g5:4 e5 | g5:2! e5 d5:4 b4"))
RIFF("Kalimba Waltz", WORLD, 4, 3, FIG(THUMB_PIANO, CHORD, .9f, 0, 4, "A...2.3.2.3."))
RIFF("Hammock Song", WORLD, 4, 3, TUNE(THUMB_PIANO, .9f, 0, 4, "e5:4! c5 a4 | c5! a4 f4 | e5! c5 g4 | d5! b4 g4"))
RIFF("Wedding Dance", WORLD, 2, 3,
    HIT(DARBUKA_DOUM, .9f, 0, "X... .... X... X... .... ...."), HIT(DARBUKA_TEK, .5f, .2f, ".... X.x. .... .... X.x. X.x."), HIT(CLAP, .32f, -.3f, ".... X... .... .... X... ...."), HIT(TAMBOURINE, .18f, .5f, "X.x. X.x. X.x. X.x. X.x. X.x."))
RIFF("Stone Circle", WORLD, 2, 3,
    HIT(FRAME_LOW, .95f, -.1f, "X... .... .... X... .... ..x."), HIT(FRAME_HIGH, .48f, .2f, ".... .... X... .... .... X..."), HIT(FRAME_SHUT, .32f, .2f, ".... x.x. .... .... x.x. ...."))
RIFF("Paddle", WORLD, 2, 3,
    HIT(LOG_LOW, .8f, -.2f, "X... .... ..x. X... .... ...."), HIT(LOG_HIGH, .58f, .3f, ".... x.x. x... .... x.x. x.x."), HIT(SHAKE_DOWN, .18f, .4f, "X.o. X.o. X.o. X.o. X.o. X.o."))
};
