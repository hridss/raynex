// SPDX-License-Identifier: Apache-2.0
// 《旷野之息》wild / fauna 物种名表（从通用层移入）。
#ifndef S2A_BOTW_SPECIES_H
#define S2A_BOTW_SPECIES_H
#include <stdint.h>
static const char *const BOTW_WILD_NAMES[] = {
    NULL,
    "Animal_Insect_A", "Animal_Insect_AA", "Animal_Insect_AB", "Animal_Insect_B",
    "Animal_Insect_C", "Animal_Insect_E", "Animal_Insect_EP", "Animal_Insect_F",
    "Animal_Insect_G", "Animal_Insect_H", "Animal_Insect_I", "Animal_Insect_K",
    "Animal_Insect_KimoP", "Animal_Insect_M", "Animal_Insect_N", "Animal_Insect_O",
    "Animal_Insect_P", "Animal_Insect_Q", "Animal_Insect_R", "Animal_Insect_S",
    "Animal_Insect_T", "Animal_Insect_X", "Animal_Insect_Z",
};

static const char *const BOTW_FAUNA_NAMES[] = {
    NULL,
    "Animal_Crow_A", "Animal_Gull_A", "Animal_Hawk_A", "Animal_Heron_A", "Animal_Heron_B",
    "Animal_LittleBird_A", "Animal_LittleBird_B", "Animal_LittleBird_C", "Animal_LittleBird_D",
    "Animal_LittleBird_E", "Animal_LittleBird_F", "Animal_Pigeon_A", "Animal_Pigeon_B",
    "Animal_Ptarmigan_A", "Animal_Ptarmigan_B", "Animal_WildDuck_A",
    "Animal_Fish_A", "Animal_Fish_B", "Animal_Fish_C", "Animal_Fish_D", "Animal_Fish_E", "Animal_Fish_F",
    "Animal_Fish_G", "Animal_Fish_H", "Animal_Fish_I", "Animal_Fish_J", "Animal_Fish_K", "Animal_Fish_L",
    "Animal_Fish_M", "Animal_Fish_X",
    "Animal_Insect_A", "Animal_Insect_AA", "Animal_Insect_AB", "Animal_Insect_B", "Animal_Insect_C",
    "Animal_Insect_E", "Animal_Insect_EP", "Animal_Insect_F", "Animal_Insect_G", "Animal_Insect_H",
    "Animal_Insect_I", "Animal_Insect_K", "Animal_Insect_KimoP", "Animal_Insect_M", "Animal_Insect_N",
    "Animal_Insect_O", "Animal_Insect_P", "Animal_Insect_Q", "Animal_Insect_R", "Animal_Insect_S",
    "Animal_Insect_T", "Animal_Insect_X", "Animal_Insect_Z",
};


#define BOTW_WILD_N (uint32_t)(sizeof BOTW_WILD_NAMES / sizeof *BOTW_WILD_NAMES)
#define BOTW_FAUNA_N (uint32_t)(sizeof BOTW_FAUNA_NAMES / sizeof *BOTW_FAUNA_NAMES)
#endif
