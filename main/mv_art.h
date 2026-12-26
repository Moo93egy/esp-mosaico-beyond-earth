// Beyond Earth for ESP-Mosaico - pictures for questions and endings, faces of the rulers, menu icons. Needs no LVGL.
#pragma once
#include "be_sim.h"

typedef enum {
    MV_PIC_NONE = 0, MV_PIC_DROUGHT, MV_PIC_WALKERS, MV_PIC_GEARS, MV_PIC_SWORDS, MV_PIC_STORM, MV_PIC_DOVE, MV_PIC_BOOK, MV_PIC_RINGS,
    MV_PIC_COMET, MV_PIC_SPY, MV_PIC_FIREWORKS, MV_PIC_MINE, MV_PIC_FLIGHT, MV_PIC_RAID, MV_PIC_SHIP, MV_PIC_GOLD, MV_PIC_MASK,
    MV_PIC_CROWD, MV_PIC_CRANE, MV_PIC_WINTER, MV_PIC_FEVER, MV_PIC_FLOOD, MV_PIC_DRUM, MV_PIC_CARAVAN, MV_PIC_TENT, MV_PIC_FIRE,
    MV_PIC_BEAST, MV_PIC_CROWN, MV_PIC_BALLOT, MV_PIC_CRADLE, MV_PIC_SUNRISE, MV_PIC_RUIN, MV_PIC_LETTER, MV_PIC_DOME, MV_PIC_TREE,
    MV_PIC_TOWER, MV_PIC_COUNT
} mv_pic_t;

#define MV_FACE_W 72
#define MV_FACE_H 81

// One task at a time: they share a drawing buffer. Colours are RGB565.
void mv_art(uint16_t *out, int w, int h, int pic, int era);           // at most 460 x 210
void mv_art_ruler(uint16_t *out, const be_game_t *g, int nation);     // MV_FACE_W x MV_FACE_H
void mv_art_icon(uint8_t *out, int size, int icon);                   // mv_icon_t, 8-bit alpha, size x size
int mv_art_decision(const be_game_t *g);                              // the picture for the open question
int mv_art_ending(int era, int ending);                               // be_end_t, 0 = the realm fell
