// capture_target.h : 記録対象（画面の範囲・ウィンドウ）の位置を調べて、画像に写す

#ifndef MOTIONCAPTURE_MOTIONCAPTURELIB_CAPTURE_TARGET_H_
#define MOTIONCAPTURE_MOTIONCAPTURELIB_CAPTURE_TARGET_H_

#include <windows.h>

#include "motion_capture_lib.h"

// ウィンドウを記録する間だけ、このスレッドをモニターごとの DPI 対応にする。
// DWM が返すウィンドウの枠（影を除いた見た目どおりの枠）は物理ピクセルなので、
// 画面の DC・マウスの位置もそろえて物理ピクセルで扱うため（範囲指定のときは何も変えない）
class ScopedTargetDpi
{
public:
	explicit ScopedTargetDpi(const McCaptureTarget& target);
	~ScopedTargetDpi();

	ScopedTargetDpi(const ScopedTargetDpi&) = delete;
	ScopedTargetDpi& operator=(const ScopedTargetDpi&) = delete;

	bool per_monitor() const { return old_context_ != nullptr; }

private:
	DPI_AWARENESS_CONTEXT old_context_ = nullptr;
};

// 記録対象の今の範囲（画面座標）。ウィンドウが閉じられているか最小化されていれば false
// ScopedTargetDpi を作った後で呼ぶ
bool GetTargetRect(const McCaptureTarget& target, const ScopedTargetDpi& dpi, RECT* rect);

// screen_dc の src を、dst_dc の (0,0)-dst_size に写す。大きさが同じならそのまま写す。
// keep_aspect なら縦横比を保って真ん中に写し、余白は黒にする（false なら dst_size いっぱいに伸ばす）。
// stretch_mode は縮小・拡大するときの SetStretchBltMode の値
void CopyScreenArea(HDC dst_dc, SIZE dst_size, HDC screen_dc, const RECT& src, bool keep_aspect, bool draw_cursor,
	int stretch_mode);

#endif  // MOTIONCAPTURE_MOTIONCAPTURELIB_CAPTURE_TARGET_H_
