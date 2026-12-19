#ifndef PC_INTERNAL_H
#define PC_INTERNAL_H
#include "pc.h"
/* Shared helpers (pc_energy.c). */
extern const uint8_t pc_base_arms[PC_TYPE_COUNT][4];
extern const uint8_t pc_internal_table[PC_TYPE_COUNT];
extern const uint8_t pc_mass_table[PC_TYPE_COUNT];
extern const uint8_t pc_valence_table[PC_TYPE_COUNT];
extern const uint8_t pc_atom_x[PC_TYPE_COUNT];
extern const uint8_t pc_atom_y[PC_TYPE_COUNT];
extern const uint8_t pc_atom_z[PC_TYPE_COUNT];
extern const uint8_t pc_atom_p[PC_TYPE_COUNT];
extern const uint8_t pc_atom_q[PC_TYPE_COUNT];
bool pc_neighbor(const PcWorld *w, int x, int y, int d, int *nx, int *ny);
const PcSite *pc_site(const PcWorld *w, int x, int y);
PcSite *pc_site_mut(PcWorld *w, int x, int y);
void pc_thermal_phase_audited(PcWorld *w, const uint8_t *reg_map, PcFluxAudit *audit);
void pc_share_phase_audited(PcWorld *w, const uint8_t *reg_map, PcFluxAudit *audit);
void pc_rules_phase_audited(PcWorld *w, PcFluxAudit *audit);
void pc_copy_phase_audited(PcWorld *w, PcFluxAudit *audit);
static inline int pc_dir_x(int d) { static const int dx[4] = {0, 1, 0, -1}; return dx[d]; }
static inline int pc_dir_y(int d) { static const int dy[4] = {-1, 0, 1, 0}; return dy[d]; }
#endif
