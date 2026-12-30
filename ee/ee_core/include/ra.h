#ifndef RA_H
#define RA_H

#include "eecore_config.h"

/* RetroAchievements (xeRAbora): EE side.
 *
 * RA_Init() installs a VBlank handler that, once per frame, reads the
 * watch list placed by the loader (eec.raWatch) and builds a snapshot
 * (struct ra_snap, protocol layout from ra_snap.h) into eec.raSnapBuf.
 * The IOP raagent module ships that snapshot to the PC client over UDP.
 *
 * Pointer chains ("RAN2"), patches ("RAX1") and changes-only ("RA1D")
 * are not implemented in this first revision: direct values only. A
 * console without chain support still reports the direct snapshot, which
 * the client accepts.
 */

void RA_Init(void);
void RA_OnVblank(void);

#endif /* RA_H */
