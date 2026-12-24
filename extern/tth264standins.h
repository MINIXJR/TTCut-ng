/*----------------------------------------------------------------------------*/
/* SPDX-License-Identifier: GPL-3.0-or-later                                  */
/*                                                                            */
/* TTCut-ng - frame-accurate video cutter                                     */
/* Copyright (c) 2024-2026 MINIXJR                                            */
/*                                                                            */
/* Free software under the GNU GPL v3 or later - see the LICENSE file.        */
/*----------------------------------------------------------------------------*/

#ifndef TTH264STANDINS_H
#define TTH264STANDINS_H

#include <QVector>
#include "tth264bitstream.h"

// Smart Cut seam, re-encode -> stream copy from a non-IDR keyframe: which of
// the re-encoded pictures ("standins") have to be released explicitly.
//
// ffmpeg's H.264 decoder ignores the end-of-sequence NAL, so the standins are
// still short-term references when the copied pictures arrive. The source's
// MMCO commands release only those whose frame_num they happen to name; the
// others would stay for good, enter the default reference lists of copied
// fields and collide with a copied picture at the next frame_num wrap
// ("illegal short term buffer state"). See docs/code-map/smart-cut.md.

struct TTStandinReleasePlan {
    int auOffset;                        // copied AU to rewrite (0 = copy start), -1 = none
    QVector<TTH264RefRelease> release;   // what ttPrependMmcoReleaseInAU gets there
};

// Replays the decoder's reference marking over the copied AUs as they are
// written and returns the standins no source command releases, plus the
// pictures whose release the MMCO neutralization emptied.
//   standinFrameNums   frame_num of the standins the decoder holds at the
//                      seam, as written to the output
//   maxNumRefFrames    max_num_ref_frames of the output SPS (sliding window)
//   frameNumDelta      added to every copied frame_num on output
//   neutralizeCount    copied AUs from the start whose marking is emptied
//   copiedAus          marking per copied AU from the copy start on (source
//                      frame_num); the replay ends with this list
TTStandinReleasePlan ttPlanStandinRelease(
    const QVector<int>& standinFrameNums,
    int maxNumRefFrames, int maxFrameNum, int frameNumDelta, int neutralizeCount,
    const QVector<QVector<TTH264PicMarking>>& copiedAus);

#endif // TTH264STANDINS_H
