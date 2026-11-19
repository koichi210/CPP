// sample_capt_area_dlg.cc : 記録領域の確認ダイアログ

#include "stdafx.h"
#include "motion_capture.h"
#include "sample_capt_area_dlg.h"
#include "afxdialogex.h"

namespace
{
	// 撮った画像を表示する最大の大きさ（ピクセル）
	constexpr int kPictureBoxWidth	= 700;
	constexpr int kPictureBoxHeight	= 400;

	// 撮り直す間隔（ミリ秒）。確認用なので、録画ほど細かくしない
	constexpr UINT_PTR kRefreshTimerId = 1;
	constexpr UINT kRefreshIntervalMs = 100;
}

IMPLEMENT_DYNAMIC(SampleCaptAreaDlg, CDialogEx)

SampleCaptAreaDlg::SampleCaptAreaDlg(const McCaptureTarget& target, BOOL draw_cursor, CWnd* parent)
	: CDialogEx(IDD, parent)
	, target_(target)
	, draw_cursor_(draw_cursor)
{
}

BEGIN_MESSAGE_MAP(SampleCaptAreaDlg, CDialogEx)
	ON_WM_DESTROY()
	ON_WM_PAINT()
	ON_WM_TIMER()
END_MESSAGE_MAP()

BOOL SampleCaptAreaDlg::OnInitDialog()
{
	CDialogEx::OnInitDialog();

	// ピクチャーコントロールは置き場所の目印にだけ使い、画像は OnPaint で自前で描く
	// （SetBitmap で毎回差し替えると、そのたびに背景を消してちらつくため）
	CWnd* picture_box = GetDlgItem(IDPC_SAMPLE);
	picture_box->GetWindowRect(&picture_rect_);
	ScreenToClient(&picture_rect_);
	picture_box->ShowWindow(SW_HIDE);

	// 記録範囲にこのダイアログが重なっても、撮った画像に自分自身が写り込まない（合わせ鏡にならない）ようにする。
	// Windows 10 2004 より前では失敗するが、そのときは重ねないように置いてもらう
	::SetWindowDisplayAffinity(GetSafeHwnd(), WDA_EXCLUDEFROMCAPTURE);

	// 最初の1枚は表示される前に撮る
	Refresh();
	SetTimer(kRefreshTimerId, kRefreshIntervalMs, nullptr);

	return TRUE;
}

void SampleCaptAreaDlg::OnDestroy()
{
	KillTimer(kRefreshTimerId);
	if (bitmap_ != nullptr)
	{
		::DeleteObject(bitmap_);
		bitmap_ = nullptr;
	}

	CDialogEx::OnDestroy();
}

void SampleCaptAreaDlg::OnTimer(UINT_PTR id_event)
{
	if (id_event == kRefreshTimerId)
	{
		Refresh();
		return;
	}
	CDialogEx::OnTimer(id_event);
}

// 記録対象を撮り直して表示する。ウィンドウが最小化・クローズされて撮れないときは、前の画像のまま
void SampleCaptAreaDlg::Refresh()
{
	RECT source_rect = {};
	HBITMAP bitmap = ::McCapturePreview(&target_, kPictureBoxWidth, kPictureBoxHeight, draw_cursor_, &source_rect);
	UpdateCaption(bitmap != nullptr, source_rect);
	if (bitmap == nullptr)
	{
		return;
	}

	BITMAP info = {};
	::GetObject(bitmap, sizeof(info), &info);
	const CSize size(info.bmWidth, info.bmHeight);

	// 小さくなったら、はみ出していた部分の古い画像を消す
	const bool shrunk = (size.cx < bitmap_size_.cx || size.cy < bitmap_size_.cy);
	const CRect old_area(picture_rect_.TopLeft(), bitmap_size_);

	if (bitmap_ != nullptr)
	{
		::DeleteObject(bitmap_);
	}
	bitmap_ = bitmap;
	bitmap_size_ = size;

	if (shrunk)
	{
		InvalidateRect(&old_area, TRUE);
	}
	const CRect new_area(picture_rect_.TopLeft(), bitmap_size_);
	InvalidateRect(&new_area, FALSE);	// 上から描くだけなので背景は消さない（ちらつかない）
}

void SampleCaptAreaDlg::UpdateCaption(bool captured, const RECT& source_rect)
{
	CString caption;
	if (!captured)
	{
		caption = _T("ウィンドウが最小化されているか、閉じられています");
	}
	else
	{
		const CRect rect(source_rect);
		caption.Format(_T("%s (%d, %d) %d x %d"),
			(target_.kind == kMcTargetWindow) ? _T("ウィンドウ") : _T("キャプチャ領域"),
			rect.left, rect.top, rect.Width(), rect.Height());
	}

	if (caption != caption_)
	{
		caption_ = caption;
		SetWindowText(caption_);
	}
}

void SampleCaptAreaDlg::OnPaint()
{
	CPaintDC dc(this);
	if (bitmap_ == nullptr)
	{
		return;
	}

	CDC mem_dc;
	mem_dc.CreateCompatibleDC(&dc);
	HGDIOBJ old_bitmap = ::SelectObject(mem_dc.GetSafeHdc(), bitmap_);
	dc.BitBlt(picture_rect_.left, picture_rect_.top, bitmap_size_.cx, bitmap_size_.cy, &mem_dc, 0, 0, SRCCOPY);
	::SelectObject(mem_dc.GetSafeHdc(), old_bitmap);
}
