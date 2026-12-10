/*
 * arrows_geo.c — turn arrow geometry table.
 *
 * AUTO-GENERATED from tools/arrow_geometry.py by
 * tools/gen_arrows_table.py — DO NOT EDIT BY HAND.
 *
 * Coordinates: per-mille of the unit drawing square (0..1000),
 * X right, Y UP from the bottom edge. The renderer (arrows.c)
 * flips Y when blitting to the canvas.
 */

#include "arrows_geo.h"

#if NAVC_ARROW_MAX_PTS < 32
#error "NAVC_ARROW_MAX_PTS too small for arrows_geo.c (primary)"
#endif

/* CONTINUE */
static const navc_pt_t navc_geo_continue_p[NAVC_ARROW_MAX_PTS] = {
    { 500,  60},
    { 500, 580},
};
static const navc_arrow_geo_t navc_geo_continue = {
    .n_primary   = 2,
    .n_secondary = 0,
    .primary     = navc_geo_continue_p,
    .secondary   = 0,
    .has_head    = 1,
};

/* SLIGHT_LEFT */
static const navc_pt_t navc_geo_slight_left_p[NAVC_ARROW_MAX_PTS] = {
    { 660,  60},
    { 660, 420},
    { 660, 430},
    { 659, 440},
    { 657, 450},
    { 655, 459},
    { 652, 469},
    { 649, 478},
    { 645, 488},
    { 641, 497},
    { 635, 505},
    { 630, 513},
    { 624, 521},
    { 617, 529},
    { 610, 536},
    { 603, 543},
    { 488, 639},
    { 373, 735},
};
static const navc_arrow_geo_t navc_geo_slight_left = {
    .n_primary   = 18,
    .n_secondary = 0,
    .primary     = navc_geo_slight_left_p,
    .secondary   = 0,
    .has_head    = 1,
};

/* LEFT */
static const navc_pt_t navc_geo_left_p[NAVC_ARROW_MAX_PTS] = {
    { 660,  60},
    { 660, 420},
    { 659, 442},
    { 655, 465},
    { 649, 486},
    { 640, 507},
    { 629, 526},
    { 616, 545},
    { 601, 561},
    { 585, 576},
    { 566, 589},
    { 547, 600},
    { 526, 609},
    { 505, 615},
    { 482, 619},
    { 460, 620},
    { 290, 620},
    { 120, 620},
};
static const navc_arrow_geo_t navc_geo_left = {
    .n_primary   = 18,
    .n_secondary = 0,
    .primary     = navc_geo_left_p,
    .secondary   = 0,
    .has_head    = 1,
};

/* SHARP_LEFT */
static const navc_pt_t navc_geo_sharp_left_p[NAVC_ARROW_MAX_PTS] = {
    { 720,  60},
    { 720, 400},
    { 717, 434},
    { 709, 466},
    { 695, 497},
    { 676, 525},
    { 653, 549},
    { 626, 569},
    { 597, 585},
    { 565, 595},
    { 531, 600},
    { 498, 599},
    { 465, 592},
    { 433, 580},
    { 404, 563},
    { 379, 541},
    { 287, 449},
    { 195, 358},
};
static const navc_arrow_geo_t navc_geo_sharp_left = {
    .n_primary   = 18,
    .n_secondary = 0,
    .primary     = navc_geo_sharp_left_p,
    .secondary   = 0,
    .has_head    = 1,
};

/* SLIGHT_RIGHT */
static const navc_pt_t navc_geo_slight_right_p[NAVC_ARROW_MAX_PTS] = {
    { 340,  60},
    { 340, 420},
    { 340, 430},
    { 341, 440},
    { 343, 450},
    { 345, 459},
    { 348, 469},
    { 351, 478},
    { 355, 488},
    { 359, 497},
    { 365, 505},
    { 370, 513},
    { 376, 521},
    { 383, 529},
    { 390, 536},
    { 397, 543},
    { 512, 639},
    { 627, 735},
};
static const navc_arrow_geo_t navc_geo_slight_right = {
    .n_primary   = 18,
    .n_secondary = 0,
    .primary     = navc_geo_slight_right_p,
    .secondary   = 0,
    .has_head    = 1,
};

/* RIGHT */
static const navc_pt_t navc_geo_right_p[NAVC_ARROW_MAX_PTS] = {
    { 340,  60},
    { 340, 420},
    { 341, 442},
    { 345, 465},
    { 351, 486},
    { 360, 507},
    { 371, 526},
    { 384, 545},
    { 399, 561},
    { 415, 576},
    { 434, 589},
    { 453, 600},
    { 474, 609},
    { 495, 615},
    { 518, 619},
    { 540, 620},
    { 710, 620},
    { 880, 620},
};
static const navc_arrow_geo_t navc_geo_right = {
    .n_primary   = 18,
    .n_secondary = 0,
    .primary     = navc_geo_right_p,
    .secondary   = 0,
    .has_head    = 1,
};

/* SHARP_RIGHT */
static const navc_pt_t navc_geo_sharp_right_p[NAVC_ARROW_MAX_PTS] = {
    { 280,  60},
    { 280, 400},
    { 283, 434},
    { 291, 466},
    { 305, 497},
    { 324, 525},
    { 347, 549},
    { 374, 569},
    { 403, 585},
    { 435, 595},
    { 469, 600},
    { 502, 599},
    { 535, 592},
    { 567, 580},
    { 596, 563},
    { 621, 541},
    { 713, 449},
    { 805, 358},
};
static const navc_arrow_geo_t navc_geo_sharp_right = {
    .n_primary   = 18,
    .n_secondary = 0,
    .primary     = navc_geo_sharp_right_p,
    .secondary   = 0,
    .has_head    = 1,
};

/* UTURN_LEFT */
static const navc_pt_t navc_geo_uturn_left_p[NAVC_ARROW_MAX_PTS] = {
    { 780,  60},
    { 780, 320},
    { 778, 353},
    { 771, 385},
    { 759, 416},
    { 743, 444},
    { 724, 471},
    { 701, 494},
    { 674, 513},
    { 646, 529},
    { 615, 541},
    { 583, 548},
    { 550, 550},
    { 517, 548},
    { 485, 541},
    { 454, 529},
    { 426, 513},
    { 399, 494},
    { 376, 471},
    { 357, 444},
    { 341, 416},
    { 329, 385},
    { 322, 353},
    { 320, 320},
    { 320, 140},
};
static const navc_arrow_geo_t navc_geo_uturn_left = {
    .n_primary   = 25,
    .n_secondary = 0,
    .primary     = navc_geo_uturn_left_p,
    .secondary   = 0,
    .has_head    = 1,
};

/* UTURN_RIGHT */
static const navc_pt_t navc_geo_uturn_right_p[NAVC_ARROW_MAX_PTS] = {
    { 220,  60},
    { 220, 320},
    { 222, 353},
    { 229, 385},
    { 241, 416},
    { 257, 444},
    { 276, 471},
    { 299, 494},
    { 326, 513},
    { 354, 529},
    { 385, 541},
    { 417, 548},
    { 450, 550},
    { 483, 548},
    { 515, 541},
    { 546, 529},
    { 574, 513},
    { 601, 494},
    { 624, 471},
    { 643, 444},
    { 659, 416},
    { 671, 385},
    { 678, 353},
    { 680, 320},
    { 680, 140},
};
static const navc_arrow_geo_t navc_geo_uturn_right = {
    .n_primary   = 25,
    .n_secondary = 0,
    .primary     = navc_geo_uturn_right_p,
    .secondary   = 0,
    .has_head    = 1,
};

/* FORK_LEFT */
static const navc_pt_t navc_geo_fork_left_p[NAVC_ARROW_MAX_PTS] = {
    { 540,  60},
    { 540, 340},
    { 540, 347},
    { 539, 354},
    { 538, 360},
    { 536, 367},
    { 534, 374},
    { 532, 380},
    { 529, 386},
    { 525, 392},
    { 522, 398},
    { 517, 403},
    { 513, 408},
    { 508, 413},
    { 503, 418},
    { 497, 422},
    { 358, 519},
    { 219, 617},
};
static const navc_pt_t navc_geo_fork_left_s[NAVC_ARROW_MAX_PTS] = {
    { 540,  60},
    { 540, 340},
    { 540, 342},
    { 540, 344},
    { 540, 345},
    { 540, 347},
    { 540, 349},
    { 540, 351},
    { 541, 353},
    { 541, 354},
    { 541, 356},
    { 541, 358},
    { 542, 360},
    { 542, 361},
    { 542, 363},
    { 543, 365},
    { 576, 521},
    { 609, 678},
};
static const navc_arrow_geo_t navc_geo_fork_left = {
    .n_primary   = 18,
    .n_secondary = 18,
    .primary     = navc_geo_fork_left_p,
    .secondary   = navc_geo_fork_left_s,
    .has_head    = 1,
};

/* FORK_RIGHT */
static const navc_pt_t navc_geo_fork_right_p[NAVC_ARROW_MAX_PTS] = {
    { 460,  60},
    { 460, 340},
    { 460, 347},
    { 461, 354},
    { 462, 360},
    { 464, 367},
    { 466, 374},
    { 468, 380},
    { 471, 386},
    { 475, 392},
    { 478, 398},
    { 483, 403},
    { 487, 408},
    { 492, 413},
    { 497, 418},
    { 503, 422},
    { 642, 519},
    { 781, 617},
};
static const navc_pt_t navc_geo_fork_right_s[NAVC_ARROW_MAX_PTS] = {
    { 460,  60},
    { 460, 340},
    { 460, 342},
    { 460, 344},
    { 460, 345},
    { 460, 347},
    { 460, 349},
    { 460, 351},
    { 459, 353},
    { 459, 354},
    { 459, 356},
    { 459, 358},
    { 458, 360},
    { 458, 361},
    { 458, 363},
    { 457, 365},
    { 424, 521},
    { 391, 678},
};
static const navc_arrow_geo_t navc_geo_fork_right = {
    .n_primary   = 18,
    .n_secondary = 18,
    .primary     = navc_geo_fork_right_p,
    .secondary   = navc_geo_fork_right_s,
    .has_head    = 1,
};

/* MERGE_LEFT */
static const navc_pt_t navc_geo_merge_left_p[NAVC_ARROW_MAX_PTS] = {
    { 500,  60},
    { 500, 660},
};
static const navc_pt_t navc_geo_merge_left_s[NAVC_ARROW_MAX_PTS] = {
    { 900,  60},
    { 900, 340},
    { 900, 349},
    { 899, 358},
    { 897, 367},
    { 895, 375},
    { 892, 384},
    { 889, 392},
    { 885, 400},
    { 881, 408},
    { 876, 415},
    { 871, 422},
    { 865, 429},
    { 858, 435},
    { 852, 441},
    { 845, 446},
    { 714, 538},
    { 582, 630},
};
static const navc_arrow_geo_t navc_geo_merge_left = {
    .n_primary   = 2,
    .n_secondary = 18,
    .primary     = navc_geo_merge_left_p,
    .secondary   = navc_geo_merge_left_s,
    .has_head    = 1,
};

/* MERGE_RIGHT */
static const navc_pt_t navc_geo_merge_right_p[NAVC_ARROW_MAX_PTS] = {
    { 500,  60},
    { 500, 660},
};
static const navc_pt_t navc_geo_merge_right_s[NAVC_ARROW_MAX_PTS] = {
    { 100,  60},
    { 100, 340},
    { 100, 349},
    { 101, 358},
    { 103, 367},
    { 105, 375},
    { 108, 384},
    { 111, 392},
    { 115, 400},
    { 119, 408},
    { 124, 415},
    { 129, 422},
    { 135, 429},
    { 142, 435},
    { 148, 441},
    { 155, 446},
    { 286, 538},
    { 418, 630},
};
static const navc_arrow_geo_t navc_geo_merge_right = {
    .n_primary   = 2,
    .n_secondary = 18,
    .primary     = navc_geo_merge_right_p,
    .secondary   = navc_geo_merge_right_s,
    .has_head    = 1,
};

/* RAMP_LEFT */
static const navc_pt_t navc_geo_ramp_left_p[NAVC_ARROW_MAX_PTS] = {
    { 600,  60},
    { 600, 360},
    { 600, 370},
    { 599, 379},
    { 597, 389},
    { 594, 398},
    { 591, 407},
    { 587, 416},
    { 583, 425},
    { 577, 433},
    { 572, 441},
    { 565, 448},
    { 558, 455},
    { 551, 462},
    { 543, 467},
    { 535, 473},
    { 379, 563},
    { 223, 653},
};
static const navc_pt_t navc_geo_ramp_left_s[NAVC_ARROW_MAX_PTS] = {
    { 400,  60},
    { 400, 660},
};
static const navc_arrow_geo_t navc_geo_ramp_left = {
    .n_primary   = 18,
    .n_secondary = 2,
    .primary     = navc_geo_ramp_left_p,
    .secondary   = navc_geo_ramp_left_s,
    .has_head    = 1,
};

/* RAMP_RIGHT */
static const navc_pt_t navc_geo_ramp_right_p[NAVC_ARROW_MAX_PTS] = {
    { 400,  60},
    { 400, 360},
    { 400, 370},
    { 401, 379},
    { 403, 389},
    { 406, 398},
    { 409, 407},
    { 413, 416},
    { 417, 425},
    { 423, 433},
    { 428, 441},
    { 435, 448},
    { 442, 455},
    { 449, 462},
    { 457, 467},
    { 465, 473},
    { 621, 563},
    { 777, 653},
};
static const navc_pt_t navc_geo_ramp_right_s[NAVC_ARROW_MAX_PTS] = {
    { 600,  60},
    { 600, 660},
};
static const navc_arrow_geo_t navc_geo_ramp_right = {
    .n_primary   = 18,
    .n_secondary = 2,
    .primary     = navc_geo_ramp_right_p,
    .secondary   = navc_geo_ramp_right_s,
    .has_head    = 1,
};

/* ROUNDABOUT */
static const navc_pt_t navc_geo_roundabout_p[NAVC_ARROW_MAX_PTS] = {
    { 186, 112},
    { 285, 129},
    { 383, 146},
    { 482, 164},
    { 496, 167},
    { 510, 170},
    { 524, 175},
    { 537, 180},
    { 550, 187},
    { 563, 194},
    { 575, 202},
    { 587, 210},
    { 598, 219},
    { 609, 229},
    { 619, 240},
    { 628, 251},
    { 637, 262},
    { 645, 274},
    { 652, 287},
    { 658, 300},
    { 664, 313},
    { 669, 327},
    { 673, 341},
    { 676, 355},
    { 678, 369},
    { 679, 384},
    { 680, 398},
    { 680, 413},
    { 678, 427},
    { 676, 442},
    { 645, 619},
    { 614, 796},
};
static const navc_arrow_geo_t navc_geo_roundabout = {
    .n_primary   = 32,
    .n_secondary = 0,
    .primary     = navc_geo_roundabout_p,
    .secondary   = 0,
    .has_head    = 1,
};

/* ARRIVE */
static const navc_pt_t navc_geo_arrive_p[NAVC_ARROW_MAX_PTS] = {
    { 670, 680},
    { 666, 718},
    { 653, 754},
    { 633, 786},
    { 606, 813},
    { 574, 833},
    { 538, 846},
    { 500, 850},
    { 462, 846},
    { 426, 833},
    { 394, 813},
    { 367, 786},
    { 347, 754},
    { 334, 718},
    { 330, 680},
    { 334, 642},
    { 347, 606},
    { 367, 574},
    { 394, 547},
    { 426, 527},
    { 462, 514},
    { 500, 510},
    { 538, 514},
    { 574, 527},
    { 606, 547},
    { 633, 574},
    { 653, 606},
    { 666, 642},
    { 670, 680},
};
static const navc_pt_t navc_geo_arrive_s[NAVC_ARROW_MAX_PTS] = {
    { 500, 500},
    { 500,  60},
};
static const navc_arrow_geo_t navc_geo_arrive = {
    .n_primary   = 29,
    .n_secondary = 2,
    .primary     = navc_geo_arrive_p,
    .secondary   = navc_geo_arrive_s,
    .has_head    = 0,
};

/* DEPART */
static const navc_pt_t navc_geo_depart_p[NAVC_ARROW_MAX_PTS] = {
    { 500,  60},
    { 500, 580},
};
static const navc_arrow_geo_t navc_geo_depart = {
    .n_primary   = 2,
    .n_secondary = 0,
    .primary     = navc_geo_depart_p,
    .secondary   = 0,
    .has_head    = 1,
};

/* Lookup order = GEO_ORDER in tools/arrow_geometry.py. */
const navc_arrow_geo_t *const navc_arrow_table[NAVC_GEO_COUNT] = {
    &navc_geo_continue,
    &navc_geo_slight_left,
    &navc_geo_left,
    &navc_geo_sharp_left,
    &navc_geo_slight_right,
    &navc_geo_right,
    &navc_geo_sharp_right,
    &navc_geo_uturn_left,
    &navc_geo_uturn_right,
    &navc_geo_fork_left,
    &navc_geo_fork_right,
    &navc_geo_merge_left,
    &navc_geo_merge_right,
    &navc_geo_ramp_left,
    &navc_geo_ramp_right,
    &navc_geo_roundabout,
    &navc_geo_arrive,
    &navc_geo_depart,
};

/* Turn-type (docs/BLE_PROTOCOL.md §4.1) -> geo index. */
/* Unmapped/reserved values fall back to geo 0 (CONTINUE). */
const uint8_t navc_turn_to_geo[256] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 0, 0, 0, 0, 0, 0, 0,
    9, 10, 11, 12, 13, 14, 0, 0, 15, 0, 0, 0, 0, 0, 0, 0,
    16, 17, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};
