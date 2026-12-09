#ifndef SUPREMACY_OFFSETS_H
#define SUPREMACY_OFFSETS_H

/* Package & binary metadata */
#define GAME_PACKAGE       "com.axlebolt.standoff2"
#define TYPE_TABLE_RVA     0xC3A65E8ULL

/* IL2CPP TypeIndex table entries */
#define TIDX_CAMERA        35814
#define TIDX_ODQ           36669
#define TIDX_GGK           67888
#define TIDX_KMC           69947

/* Il2CppClass runtime offsets */
#define OFF_CLASS_BYVAL    0x28
#define OFF_CLASS_ELEM     0x80

/* Camera (kmc -> Camera -> native Camera) */
#define OFF_KMC_CAMERA     0x20
#define OFF_CAM_NATIVE     0x10
#define OFF_CNAT_VIEW      0x70
#define OFF_CNAT_VP        0xF0

/* World (ggk -> nba -> ibc -> bwol) */
#define OFF_GGK_YLK        0x30
#define OFF_GGK_NBA        0x40
#define OFF_GGK_WIP        0x90
#define OFF_NBA_IBC        0x30
#define OFF_IBC_BWOL       0x18
#define OFF_BWOL_ITEMS     0x10
#define OFF_BWOL_COUNT     0x18

/* Snapshot / Actor / Nickname (wip -> rcp -> uwa -> jjw) */
#define OFF_YLK_WUU        0x10
#define OFF_WIP_TICK       0x18
#define OFF_WIP_RCP        0x28
#define OFF_WIP_LIST       0x30
#define OFF_UWA_ID10       0x10
#define OFF_UWA_OWNER_ID   0x13
#define OFF_UWA_UID        0x18
#define OFF_UWA_PROPS      0x28
#define OFF_JJW_TEAM       0x10
#define OFF_JJW_NICK       0x18
#define OFF_JJW_TAG        0x20

/* Player (odq : wwv) */
#define OFF_ODQ_OWNER_ID   0x14
#define OFF_ODQ_CPA        0x20
#define OFF_ODQ_MTC        0x68
#define OFF_ODQ_YDM        0x70
#define OFF_ODQ_IS_LOCAL   0x80
#define OFF_ODQ_TEAM       0x90

/* Transform chain (mtc -> Transform -> native -> hierarchy -> trsx) */
#define OFF_MTC_TF         0x28
#define OFF_TF_NAT         0x10
#define OFF_NAT_HIER       0x28
#define OFF_NAT_IDX        0x30
#define OFF_HIER_TRSX      0x18
#define STRIDE_TRSX        0x30

/* Skeleton (cpa.gaio -> fsk -> bis -> CharacterBindings -> BonesDictionary) */
#define OFF_FSK_BIS        0x60
#define OFF_BIS_BINDINGS   0x30
#define OFF_BINDINGS_BONES 0x20
#define OFF_DICT_ENTRIES   0x18
#define OFF_DICT_COUNT     0x20

/* Health & Weapon */
#define OFF_YDM_HP         0x10
#define OFF_CPA_GAIO       0x10
#define OFF_COMP_UYG       0x60
#define OFF_UYG_SLOT       0x18
#define OFF_UYG_JRX        0x80
#define OFF_JRX_WID        0x10

/* Limits & constants */
#define MAX_REGS           8192
#define MAX_PLAYERS        64
#define MAX_BWOL           256
#define PLAYER_HEIGHT_M    1.75f

#endif
