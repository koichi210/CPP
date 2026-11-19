// capture_target.cc : 記録対象（画面の範囲・ウィンドウ）の位置を調べて、画像に写す

#include "capture_target.h"

#include <dwmapi.h>

#include <algorithm>

#pragma comment(lib, "dwmapi.lib")

namespace
{
	// Windows 10 1607 より前には無いので、あれば使う
	using SetThreadDpiAwarenessContextFunc = DPI_AWARENESS_CONTEXT(WINAPI*)(DPI_AWARENESS_CONTEXT);

	SetThreadDpiAwarenessContextFunc GetSetThreadDpiAwarenessContext()
	{
		static const auto kFunc = reinterpret_cast<SetThreadDpiAwarenessContextFunc>(
			::GetProcAddress(::GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext"));
		return kFunc;
	}

	// マウスポインタを画像に描き込む
	// origin は写した範囲の左上（画面座標）、scale_x / scale_y は縮小・拡大の倍率、offset は画像上で写した位置
	void DrawCursor(HDC hdc, POINT origin, double scale_x, double scale_y, POINT offset)
	{
		CURSORINFO cursor_info = {};
		cursor_info.cbSize = sizeof(CURSORINFO);
		if (!::GetCursorInfo(&cursor_info) || !(cursor_info.flags & CURSOR_SHOWING))
		{
			return;
		}

		ICONINFO icon_info;
		if (!::GetIconInfo(cursor_info.hCursor, &icon_info))
		{
			return;
		}

		const int x = offset.x + static_cast<int>((cursor_info.ptScreenPos.x - origin.x) * scale_x) - static_cast<int>(icon_info.xHotspot);
		const int y = offset.y + static_cast<int>((cursor_info.ptScreenPos.y - origin.y) * scale_y) - static_cast<int>(icon_info.yHotspot);
		::DrawIcon(hdc, x, y, cursor_info.hCursor);

		// GetIconInfo が作ったビットマップは呼び出し側で解放する
		if (icon_info.hbmMask)
		{
			::DeleteObject(icon_info.hbmMask);
		}
		if (icon_info.hbmColor)
		{
			::DeleteObject(icon_info.hbmColor);
		}
	}
}

ScopedTargetDpi::ScopedTargetDpi(const McCaptureTarget& target)
{
	if (target.kind != kMcTargetWindow)
	{
		return;
	}

	const auto set_context = GetSetThreadDpiAwarenessContext();
	if (set_context == nullptr)
	{
		return;
	}
	old_context_ = set_context(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	if (old_context_ == nullptr)
	{
		// V2 は Windows 10 1703 から
		old_context_ = set_context(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE);
	}
}

ScopedTargetDpi::~ScopedTargetDpi()
{
	if (old_context_ != nullptr)
	{
		GetSetThreadDpiAwarenessContext()(old_context_);
	}
}

bool GetTargetRect(const McCaptureTarget& target, const ScopedTargetDpi& dpi, RECT* rect)
{
	if (target.kind != kMcTargetWindow)
	{
		*rect = target.rect;
		return !::IsRectEmpty(rect);
	}

	if (!::IsWindow(target.window) || ::IsIconic(target.window))
	{
		return false;
	}

	// GetWindowRect は見えない枠（リサイズ用の余白・影）まで含むので、DWM に見た目どおりの枠を聞く。
	// DWM の値は物理ピクセルなので、スレッドをモニターごとの DPI 対応にできたときだけ使う
	if (!dpi.per_monitor()
		|| FAILED(::DwmGetWindowAttribute(target.window, DWMWA_EXTENDED_FRAME_BOUNDS, rect, sizeof(RECT))))
	{
		if (!::GetWindowRect(target.window, rect))
		{
			return false;
		}
	}
	return !::IsRectEmpty(rect);
}

void CopyScreenArea(HDC dst_dc, SIZE dst_size, HDC screen_dc, const RECT& src, bool keep_aspect, bool draw_cursor,
	int stretch_mode)
{
	const int src_width = src.right - src.left;
	const int src_height = src.bottom - src.top;
	if (src_width <= 0 || src_height <= 0)
	{
		return;
	}

	// 写す先（画像上の位置と大きさ）
	POINT offset = {};
	SIZE size = dst_size;
	if (keep_aspect)
	{
		const double scale = (std::min)(static_cast<double>(dst_size.cx) / src_width,
			static_cast<double>(dst_size.cy) / src_height);
		size.cx = (std::max)(1, static_cast<int>(src_width * scale + 0.5));
		size.cy = (std::max)(1, static_cast<int>(src_height * scale + 0.5));
		offset.x = (dst_size.cx - size.cx) / 2;
		offset.y = (dst_size.cy - size.cy) / 2;
		if (size.cx != dst_size.cx || size.cy != dst_size.cy)
		{
			::PatBlt(dst_dc, 0, 0, dst_size.cx, dst_size.cy, BLACKNESS);
		}
	}

	if (src_width == size.cx && src_height == size.cy)
	{
		::BitBlt(dst_dc, offset.x, offset.y, size.cx, size.cy, screen_dc, src.left, src.top, SRCCOPY);
	}
	else
	{
		::SetStretchBltMode(dst_dc, stretch_mode);
		if (stretch_mode == HALFTONE)
		{
			::SetBrushOrgEx(dst_dc, 0, 0, nullptr);
		}
		::StretchBlt(dst_dc, offset.x, offset.y, size.cx, size.cy,
			screen_dc, src.left, src.top, src_width, src_height, SRCCOPY);
	}

	if (draw_cursor)
	{
		DrawCursor(dst_dc, POINT{ src.left, src.top },
			static_cast<double>(size.cx) / src_width, static_cast<double>(size.cy) / src_height, offset);
	}
}
