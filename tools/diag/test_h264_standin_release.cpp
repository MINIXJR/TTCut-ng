// Gate for the standin release at the PAFF seam (spec 2026-12-24-paff-poc-anchor):
//  - ttPrependMmcoReleaseInAU writes one MMCO 1 per field in front of the
//    source's commands and keeps the slice data where the entropy coder
//    expects it (CAVLC and CABAC);
//  - ttReadH264MarkingInAU reads that marking back;
//  - ttPlanStandinRelease finds the standins no source command releases, at
//    the copy keyframe and behind a neutralized span.
//   test_h264_standin_release      exit 0 = PASS, 1 = FAIL
#include <cstdio>
#include <QByteArray>
#include "avstream/ttbitstream.h"
#include "extern/tth264bitstream.h"
#include "extern/tth264standins.h"

static constexpr int kFnBits = 4;
static constexpr int kPocBits = 6;
static int failures = 0;

static void check(bool ok, const char* what)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

// Top-field P slice (nal_ref_idc 2), frame_num 3, PAFF stream. `ours` are the
// MMCO 1 diffs expected in front of the source's command (diff 2), if any.
static QByteArray fieldSlice(bool cabac, bool srcMmco, const QVector<int>& ours)
{
    TTBitWriter w;
    w.bits(0x41, 8);          // nal_ref_idc 2, type 1
    w.ue(0);                  // first_mb_in_slice
    w.ue(5);                  // slice_type P
    w.ue(0);                  // pic_parameter_set_id
    w.bits(3, kFnBits);       // frame_num
    w.bits(1, 1);             // field_pic_flag
    w.bits(0, 1);             // bottom_field_flag
    w.bits(10, kPocBits);     // pic_order_cnt_lsb
    w.bits(0, 1);             // num_ref_idx_active_override_flag
    w.bits(0, 1);             // ref_pic_list_modification_flag_l0
    const bool adaptive = srcMmco || !ours.isEmpty();
    w.bits(adaptive, 1);      // adaptive_ref_pic_marking_mode_flag
    for (int d : ours) { w.ue(1); w.ue(uint32_t(d)); }
    if (srcMmco) { w.ue(1); w.ue(2); }
    if (adaptive) w.ue(0);
    if (cabac) w.ue(1);       // cabac_init_idc
    w.se(-3);                 // slice_qp_delta
    w.ue(0); w.se(1); w.se(-1);  // deblocking
    if (cabac) {
        w.alignWith(1);
        for (int i = 0; i < 12; ++i) w.bits(uint32_t((i * 29 + 5) & 0xFF), 8);
    } else {
        for (int i = 0; i < 12; ++i) w.bits(uint32_t((i * 53 + 7) & 0xFF), 8);
        w.bits(0x5, 3);
        w.rbspTrailingBits();
    }
    return w.data();
}

static TTH264PicMarking pic(int refIdc, int fn, bool bottom, const QVector<int>& diffs)
{
    return { 1, refIdc, fn, true, bottom, !diffs.isEmpty(), diffs, false, true };
}

static bool sameRelease(QVector<TTH264RefRelease> got, const QVector<TTH264RefRelease>& want)
{
    if (got.size() != want.size()) return false;
    for (const TTH264RefRelease& w : want) {
        bool found = false;
        for (const TTH264RefRelease& g : got)
            if (g.frameNum == w.frameNum && g.fieldMask == w.fieldMask) found = true;
        if (!found) return false;
    }
    return true;
}

int main()
{
    const QByteArray sc("\x00\x00\x00\x01", 4);

    // --- prepend: frame_num 3, top field. Standin 1 both fields: same parity
    // diff 2*2-1 = 3, other parity 2*2 = 4. Standin 15 (wrapped, 4 back) top
    // field only: 2*4-1 = 7.
    const QVector<TTH264RefRelease> rel = { { 1, 3 }, { 15, 1 } };
    for (bool cabac : { false, true }) {
        const TTH264PpsInfo pps = { cabac, false, true, false, false, 0, 0, 0, true };
        for (bool srcMmco : { true, false }) {
            bool applied = false;
            const QByteArray out = ttPrependMmcoReleaseInAU(
                sc + ttNalFromRbsp(fieldSlice(cabac, srcMmco, {})),
                kFnBits, kPocBits, false, pps, rel, &applied);
            const bool ok = applied
                && ttRbspFromNal(out.mid(4)) == fieldSlice(cabac, srcMmco, { 3, 4, 7 });
            char what[96];
            snprintf(what, sizeof what, "prepend %s, source %s MMCO", cabac ? "CABAC" : "CAVLC",
                     srcMmco ? "with" : "without");
            check(ok, what);
        }
        {
            const QByteArray au = sc + ttNalFromRbsp(fieldSlice(cabac, true, {}));
            const QVector<TTH264PicMarking> m =
                ttReadH264MarkingInAU(au, kFnBits, kPocBits, false, pps);
            check(m.size() == 1 && m[0].readable && m[0].frameNum == 3 && m[0].isField
                  && !m[0].bottomField && m[0].adaptive && m[0].unrefDiffs == QVector<int>{ 2 },
                  cabac ? "read marking CABAC" : "read marking CAVLC");
        }
    }

    // --- model, copy keyframe without leading pictures (JM fixture layout):
    // 8 standins fn 7..0, MaxFrameNum 16; every first field releases the
    // frame before it (diffs 2 and 1), second fields carry no command.
    {
        QVector<QVector<TTH264PicMarking>> aus;
        for (int fn = 8; fn < 8 + 20; ++fn)
            aus.append({ pic(2, fn % 16, false, { 2, 1 }), pic(2, fn % 16, true, {}) });
        const TTStandinReleasePlan plan =
            ttPlanStandinRelease({ 7, 6, 5, 4, 3, 2, 1, 0 }, 8, 16, 0, 0, aus);
        check(plan.auOffset == 0 && sameRelease(plan.release,
              { { 6, 3 }, { 5, 3 }, { 4, 3 }, { 3, 3 }, { 2, 3 }, { 1, 3 }, { 0, 3 } }),
              "model: orphans released at the keyframe, the source's target is not");
    }

    // --- model, one neutralized AU (keyframe) and a non-reference picture:
    // the emptied command's target (standin 7) joins the orphans, the
    // release moves to the first reference picture behind the span.
    {
        QVector<QVector<TTH264PicMarking>> aus;
        aus.append({ pic(2, 8, false, { 2, 1 }), pic(2, 8, true, {}) });
        aus.append({ pic(0, 9, false, {}), pic(0, 9, true, {}) });
        for (int fn = 9; fn < 9 + 20; ++fn)
            aus.append({ pic(2, fn % 16, false, { 2, 1 }), pic(2, fn % 16, true, {}) });
        const TTStandinReleasePlan plan =
            ttPlanStandinRelease({ 7, 6, 5 }, 8, 16, 0, 1, aus);
        check(plan.auOffset == 2 && sameRelease(plan.release, { { 7, 3 }, { 6, 3 }, { 5, 3 } }),
              "model: release behind the neutralized span, emptied target included");
    }

    // --- model, nothing to do: the source releases the only standin itself
    {
        QVector<QVector<TTH264PicMarking>> aus;
        for (int fn = 8; fn < 12; ++fn)
            aus.append({ pic(2, fn, false, { 2, 1 }), pic(2, fn, true, {}) });
        const TTStandinReleasePlan plan = ttPlanStandinRelease({ 7 }, 8, 16, 0, 0, aus);
        check(plan.auOffset == -1 && plan.release.isEmpty(), "model: no orphan, no rewrite");
    }

    printf("%s\n", failures ? "STANDIN-RELEASE FAIL" : "STANDIN-RELEASE PASS");
    return failures ? 1 : 0;
}
