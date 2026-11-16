#ifndef __PREF_INDIRECT_H__
#define __PREF_INDIRECT_H__

#include "pref_common.h"

void pref_indirect_init(HWP* hwp);
void pref_indirect_dl0_miss(Addr lineAddr, Addr loadPC);
void pref_indirect_dl0_hit(Addr lineAddr, Addr loadPC);
void pref_indirect_umlc_miss(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist);
void pref_indirect_umlc_hit(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist);
void pref_indirect_ul1_miss(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist);
void pref_indirect_ul1_hit(uns8 proc_id, Addr lineAddr, Addr loadPC, uns32 global_hist);

#endif /* __PREF_INDIRECT_H__ */
