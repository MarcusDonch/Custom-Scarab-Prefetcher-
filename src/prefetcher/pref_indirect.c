#include <stdint.h>
#include "prefetcher/pref_indirect.h"

#include <string.h>
#include "globals/assert.h"
#include "globals/global_defs.h"
#include "globals/global_types.h"
#include "globals/global_vars.h"
#include "memory/memory.param.h"
#include "prefetcher/pref.param.h"
#include "prefetcher/pref_common.h"

/*
 * Hardware Storage Accounting (< 256 KB total limit):
 * 1. PC Stride/Delta History Table: 512 entries * ~24 bytes = 12.0 KB
 * 2. Indirect / Delta-Pair Correlation Table: 512 entries * ~20 bytes = 10.0 KB
 * Total metadata for pref_indirect = 22.0 KB
 */
#define IND_PC_ENTRIES   512
#define IND_PAIR_ENTRIES 512

typedef struct {
  Addr    pc_tag;
  Addr    last_line;
  int64_t stride1;
  int64_t stride2;
  uint8_t conf;
  uint8_t valid;
} Ind_PC_Entry;

typedef struct {
  Addr    trigger_pc;
  int64_t target_offset;   // Learned pointer/indirect line delta from trigger stream
  int64_t secondary_off;   // Secondary correlated line offset
  uint8_t conf;            // 3-bit saturating confidence (0..7)
  uint8_t valid;
} Ind_Pair_Entry;

static Ind_PC_Entry   pc_hist[IND_PC_ENTRIES];
static Ind_Pair_Entry pair_table[IND_PAIR_ENTRIES];
static Addr           recent_miss_pc[4];
static Addr           recent_miss_line[4];
static uint8_t        recent_ptr = 0;

static HWP_Info* ind_hwp_info = NULL;
static HWP_Type  ind_dcache_dest = PREF_TO_DCACHE;
static HWP_Type  ind_umlc_dest   = PREF_TO_UMLC;
static Flag      ind_dcache_en   = FALSE;
static Flag      ind_umlc_en     = FALSE;

void pref_indirect_init(HWP* hwp) {
  memset(pc_hist, 0, sizeof(pc_hist));
  memset(pair_table, 0, sizeof(pair_table));
  memset(recent_miss_pc, 0, sizeof(recent_miss_pc));
  memset(recent_miss_line, 0, sizeof(recent_miss_line));
  recent_ptr = 0;

  ind_hwp_info = hwp->hwp_info;
  if (pref_hwp_instance_enabled(hwp, PREF_TRAIN_LEVEL_DCACHE)) {
    ind_dcache_en   = TRUE;
    ind_dcache_dest = pref_hwp_instance_dest(hwp, PREF_TRAIN_LEVEL_DCACHE);
  }
  if (pref_hwp_instance_enabled(hwp, PREF_TRAIN_LEVEL_UMLC)) {
    ind_umlc_en   = TRUE;
    ind_umlc_dest = pref_hwp_instance_dest(hwp, PREF_TRAIN_LEVEL_UMLC);
  }
}

static void pref_indirect_train_and_issue(uns8 proc_id, HWP_Type dest, Addr lineAddr, Addr loadPC) {
  if (loadPC == 0 || !ind_hwp_info) return;

  Addr line_idx = lineAddr >> LOG2(DCACHE_LINE_SIZE);
  uns32 idx     = (loadPC >> 2) & (IND_PC_ENTRIES - 1);
  Ind_PC_Entry* e = &pc_hist[idx];

  if (e->valid && e->pc_tag == (loadPC >> 11)) {
    int64_t delta = (int64_t)line_idx - (int64_t)e->last_line;
    if (delta != 0) {
      // Check 2-delta repeating pattern (captures irregular striding & struct fields)
      if (delta == e->stride1 || (delta == e->stride2 && e->stride1 != 0)) {
        if (e->conf < 7) e->conf++;
      } else {
        if (e->conf > 0) e->conf--;
      }
      e->stride2 = e->stride1;
      e->stride1 = delta;

      // Issue lookahead prefetch when confident
      if (e->conf >= 3) {
        Addr pf1 = (Addr)((int64_t)line_idx + e->stride1);
        pref_addto_dest_req_queue(proc_id, dest, pf1, ind_hwp_info->id);
        if (e->conf >= 5 && e->stride2 != 0) {
          Addr pf2 = (Addr)((int64_t)pf1 + e->stride2);
          pref_addto_dest_req_queue(proc_id, dest, pf2, ind_hwp_info->id);
        }
      }
    }
    e->last_line = line_idx;
  } else {
    e->valid     = 1;
    e->pc_tag    = (loadPC >> 11);
    e->last_line = line_idx;
    e->stride1   = 0;
    e->stride2   = 0;
    e->conf      = 1;
  }

  // Correlate current miss with recent trigger load PCs (captures A[B[i]] & pointer chains)
  for (int i = 0; i < 4; i++) {
    Addr trig_pc   = recent_miss_pc[i];
    Addr trig_line = recent_miss_line[i];
    if (trig_pc == 0 || trig_pc == loadPC) continue;

    int64_t rel_offset = (int64_t)line_idx - (int64_t)trig_line;
    // Filter out huge random page jumps beyond +/- 256 cache lines (16 KB)
    if (rel_offset == 0 || rel_offset > 256 || rel_offset < -256) continue;

    uns32 pidx = ((trig_pc >> 2) ^ (loadPC >> 4)) & (IND_PAIR_ENTRIES - 1);
    Ind_Pair_Entry* pe = &pair_table[pidx];
    if (pe->valid && pe->trigger_pc == trig_pc) {
      if (pe->target_offset == rel_offset) {
        if (pe->conf < 7) pe->conf++;
      } else {
        pe->secondary_off = pe->target_offset;
        pe->target_offset = rel_offset;
        if (pe->conf > 0) pe->conf--;
      }
    } else {
      pe->valid         = 1;
      pe->trigger_pc    = trig_pc;
      pe->target_offset = rel_offset;
      pe->secondary_off = 0;
      pe->conf          = 2;
    }
  }

  // Trigger correlated indirect target prefetch if current loadPC is a known trigger
  uns32 lookup_idx = ((loadPC >> 2) ^ (line_idx & 0xFF)) & (IND_PAIR_ENTRIES - 1);
  Ind_Pair_Entry* match = &pair_table[lookup_idx];
  if (match->valid && match->trigger_pc == loadPC && match->conf >= 3) {
    Addr target_line = (Addr)((int64_t)line_idx + match->target_offset);
    pref_addto_dest_req_queue(proc_id, dest, target_line, ind_hwp_info->id);
  }

  recent_miss_pc[recent_ptr]   = loadPC;
  recent_miss_line[recent_ptr] = line_idx;
  recent_ptr = (recent_ptr + 1) & 3;
}

void pref_indirect_dl0_miss(Addr lineAddr, Addr loadPC) {
  if (ind_dcache_en) pref_indirect_train_and_issue(0, ind_dcache_dest, lineAddr, loadPC);
}

void pref_indirect_dl0_hit(Addr lineAddr, Addr loadPC) {
  if (ind_dcache_en) pref_indirect_train_and_issue(0, ind_dcache_dest, lineAddr, loadPC);
}

void pref_indirect_umlc_miss(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist) {
  if (ind_umlc_en) pref_indirect_train_and_issue(proc_id, ind_umlc_dest, lineAddr, loadPC);
}

void pref_indirect_umlc_hit(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist) {
  if (ind_umlc_en) pref_indirect_train_and_issue(proc_id, ind_umlc_dest, lineAddr, loadPC);
}

void pref_indirect_ul1_miss(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist) {
  (void)proc_id; (void)lineAddr; (void)loadPC; (void)global_hist;
}

void pref_indirect_ul1_hit(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist) {
  (void)proc_id; (void)lineAddr; (void)loadPC; (void)global_hist;
}
