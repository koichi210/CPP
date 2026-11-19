// motion_capture_lib.cc : DLL から公開する C API

#include "motion_capture_lib.h"

#include <algorithm>
#include <new>

#include "capture_target.h"
#include "screen_recorder.h"

struct McRecorder
{
	ScreenRecorder recorder;
};

MC_API McRecorder* WINAPI McCreateRecorder(void)
{
	return new (std::nothrow) McRecorder();
}

MC_API void WINAPI McDestroyRecorder(McRecorder* recorder)
{
	delete recorder;
}

MC_API int WINAPI McRecord(McRecorder* recorder, const McSettings* settings, McRecordInfo* info)
{
	McRecordInfo local_info = {};
	McRecordInfo* out = (info != nullptr) ? info : &local_info;
	if (recorder == nullptr || settings == nullptr || settings->struct_size != sizeof(McSettings)
		|| settings->file_path == nullptr || settings->frame_rate == 0)
	{
		*out = {};
		out->struct_size = sizeof(McRecordInfo);
		return kMcErrorInvalidArg;
	}
	return recorder->recorder.Record(*settings, out);
}

MC_API void WINAPI McStopRecord(McRecorder* recorder)
{
	if (recorder != nullptr)
	{
		recorder->recorder.Stop();
	}
}

MC_API BOOL WINAPI McGetTargetRect(const McCaptureTarget* target, RECT* rect)
{
	if (target == nullptr || rect == nullptr)
	{
		return FALSE;
	}
	ScopedTargetDpi dpi(*target);
	return GetTargetRect(*target, dpi, rect) ? TRUE : FALSE;
}

MC_API HBITMAP WINAPI McCapturePreview(const McCaptureTarget* target, int max_width, int max_height,
	BOOL draw_cursor, RECT* source_rect)
{
	if (target == nullptr || max_width <= 0 || max_height <= 0)
	{
		return nullptr;
	}

	ScopedTargetDpi dpi(*target);
	RECT src;
	if (!GetTargetRect(*target, dpi, &src))
	{
		return nullptr;
	}
	if (source_rect != nullptr)
	{
		*source_rect = src;
	}

	// 縦横比を保ったまま、表示枠に収まる大きさ（拡大はしない）
	const int src_width = src.right - src.left;
	const int src_height = src.bottom - src.top;
	const double scale = (std::min)({ 1.0,
		static_cast<double>(max_width) / src_width,
		static_cast<double>(max_height) / src_height });
	const SIZE size = { (std::max)(1, static_cast<int>(src_width * scale)), (std::max)(1, static_cast<int>(src_height * scale)) };

	HDC dc_screen = ::GetDC(nullptr);
	HDC mem_dc = ::CreateCompatibleDC(dc_screen);
	HBITMAP bitmap = ::CreateCompatibleBitmap(dc_screen, size.cx, size.cy);
	if (bitmap != nullptr)
	{
		HBITMAP old_bitmap = static_cast<HBITMAP>(::SelectObject(mem_dc, bitmap));
		// 確認用なので、録画より時間をかけてきれいに縮める
		CopyScreenArea(mem_dc, size, dc_screen, src, false, draw_cursor != FALSE, HALFTONE);
		::SelectObject(mem_dc, old_bitmap);
	}
	::DeleteDC(mem_dc);
	::ReleaseDC(nullptr, dc_screen);

	return bitmap;
}
