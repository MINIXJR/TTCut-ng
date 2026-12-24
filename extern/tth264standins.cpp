/*----------------------------------------------------------------------------*/
/* SPDX-License-Identifier: GPL-3.0-or-later                                  */
/*                                                                            */
/* TTCut-ng - frame-accurate video cutter                                     */
/* Copyright (c) 2024-2026 MINIXJR                                            */
/*                                                                            */
/* Free software under the GNU GPL v3 or later - see the LICENSE file.        */
/*----------------------------------------------------------------------------*/

#include "tth264standins.h"

namespace {

struct RefPic {
    int  frameNum;
    int  fields;     // 1 top, 2 bottom
    bool standin;
    int  au;         // copied AU offset, -1 for a standin
};

void addRelease(QVector<TTH264RefRelease>& list, int frameNum, int fields)
{
    for (TTH264RefRelease& r : list)
        if (r.frameNum == frameNum) { r.fieldMask |= fields; return; }
    list.append({ frameNum, fields });
}

// One replay with `release` applied at the insertion AU. Returns the standins
// (and fields) that are left at the end or met by a copied picture of the
// same frame_num; fills insertAu and, on request, the emptied commands whose
// target is still referenced at the insertion AU.
QVector<TTH264RefRelease> replay(
    const QVector<int>& standinFrameNums,
    int maxNumRefFrames, int maxFrameNum, int frameNumDelta, int neutralizeCount,
    const QVector<QVector<TTH264PicMarking>>& copiedAus,
    const QVector<TTH264RefRelease>& release,
    int& insertAu, QVector<TTH264RefRelease>* emptiedStillThere)
{
    auto mod = [maxFrameNum](int v) { return ((v % maxFrameNum) + maxFrameNum) % maxFrameNum; };

    QVector<RefPic> dpb;                  // newest first, like ffmpeg's short_ref
    for (int fn : standinFrameNums)
        dpb.append({ fn, 3, true, -1 });

    auto unref = [&dpb](int frameNum, int fields) {
        for (int k = 0; k < dpb.size(); ++k) {
            if (dpb[k].frameNum != frameNum) continue;
            dpb[k].fields &= ~fields;
            if (!dpb[k].fields) dpb.remove(k);
            return;
        }
    };

    QVector<TTH264RefRelease> leftover, emptied;
    insertAu = -1;
    bool cleared = false;

    for (int au = 0; au < copiedAus.size() && !cleared; ++au) {
        const bool neutral = au < neutralizeCount;
        const QVector<TTH264PicMarking>& pics = copiedAus[au];
        for (int p = 0; p < pics.size(); ++p) {
            const TTH264PicMarking& m = pics[p];
            if (m.clearsAll) { dpb.clear(); cleared = true; break; }   // IDR / MMCO 5
            if (m.nalRefIdc == 0) continue;

            const int frameNum = mod(m.frameNum + frameNumDelta);
            const int parity = m.isField ? (m.bottomField ? 2 : 1) : 3;
            const bool secondField = m.isField && !dpb.isEmpty() && dpb[0].au == au
                                     && dpb[0].frameNum == frameNum && !(dpb[0].fields & parity);

            // MMCO 1 target (H.264 8.2.4.1): picNumX = CurrPicNum - (diff + 1)
            auto target = [&](int diff) -> TTH264RefRelease {
                if (!m.isField)
                    return { mod(frameNum - diff - 1), 3 };
                const int picNum = 2 * frameNum - diff;          // CurrPicNum = 2*fn + 1
                const int wrap = (picNum >= 0) ? picNum / 2 : -((1 - picNum) / 2);
                return { mod(wrap), (picNum & 1) ? parity : 3 - parity };
            };

            bool adaptive = !neutral && m.adaptive;
            if (neutral)
                for (int diff : m.unrefDiffs) {
                    const TTH264RefRelease t = target(diff);
                    addRelease(emptied, t.frameNum, t.fieldMask);
                }

            if (insertAu < 0 && !neutral && p == 0) {
                insertAu = au;
                if (emptiedStillThere)
                    for (const TTH264RefRelease& e : emptied)
                        for (const RefPic& r : dpb)
                            if (r.frameNum == e.frameNum && (r.fields & e.fieldMask))
                                addRelease(*emptiedStillThere, r.frameNum, r.fields & e.fieldMask);
                for (const TTH264RefRelease& r : release)
                    unref(r.frameNum, r.fieldMask);
                if (!release.isEmpty()) adaptive = true;   // the rewritten slice
            }

            if (!neutral)
                for (int diff : m.unrefDiffs) {
                    const TTH264RefRelease t = target(diff);
                    unref(t.frameNum, t.fieldMask);
                }

            if (secondField) {
                dpb[0].fields |= parity;
                continue;
            }
            if (!adaptive && dpb.size() >= maxNumRefFrames && !dpb.isEmpty())
                dpb.removeLast();                           // sliding window
            for (int k = 0; k < dpb.size(); ++k) {
                if (dpb[k].frameNum != frameNum) continue;  // frame_num wrapped onto it
                if (dpb[k].standin) addRelease(leftover, frameNum, dpb[k].fields);
                dpb.remove(k);
                break;
            }
            dpb.prepend({ frameNum, parity, false, au });
        }
    }
    for (const RefPic& r : dpb)
        if (r.standin) addRelease(leftover, r.frameNum, r.fields);
    return leftover;
}

} // namespace

TTStandinReleasePlan ttPlanStandinRelease(
    const QVector<int>& standinFrameNums,
    int maxNumRefFrames, int maxFrameNum, int frameNumDelta, int neutralizeCount,
    const QVector<QVector<TTH264PicMarking>>& copiedAus)
{
    TTStandinReleasePlan plan = { -1, {} };
    if (maxFrameNum <= 0)
        return plan;

    // First replay: what the emptied commands would have released. Then add
    // the leftover standins until none remains - releasing one changes when
    // the sliding window acts, so the replay is repeated (a standin is added
    // at most once, hence the bound).
    int insertAu = -1;
    QVector<TTH264RefRelease> release;
    QVector<TTH264RefRelease> leftover = replay(standinFrameNums, maxNumRefFrames, maxFrameNum,
        frameNumDelta, neutralizeCount, copiedAus, {}, insertAu, &release);
    for (int pass = 0; pass <= standinFrameNums.size(); ++pass) {
        if (pass > 0 || !release.isEmpty())
            leftover = replay(standinFrameNums, maxNumRefFrames, maxFrameNum, frameNumDelta,
                              neutralizeCount, copiedAus, release, insertAu, nullptr);
        if (leftover.isEmpty()) break;
        for (const TTH264RefRelease& r : leftover)
            addRelease(release, r.frameNum, r.fieldMask);
    }
    if (insertAu >= 0 && !release.isEmpty()) {
        plan.auOffset = insertAu;
        plan.release = release;
    }
    return plan;
}
