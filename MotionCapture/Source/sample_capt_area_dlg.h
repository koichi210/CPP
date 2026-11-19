// sample_capt_area_dlg.h : 記録領域の確認ダイアログ

#ifndef MOTIONCAPTURE_SOURCE_SAMPLE_CAPT_AREA_DLG_H_
#define MOTIONCAPTURE_SOURCE_SAMPLE_CAPT_AREA_DLG_H_

#include "motion_capture_lib.h"

// 記録対象（範囲・ウィンドウ）を一定間隔で撮り直して、縮小して表示する（開いている間はライブで見られる）
class SampleCaptAreaDlg : public CDialogEx
{
	DECLARE_DYNAMIC(SampleCaptAreaDlg)

public:
	SampleCaptAreaDlg(const McCaptureTarget& target, BOOL draw_cursor, CWnd* parent = nullptr);

	enum { IDD = IDD_SAMPLE_CAPT_AREA_DIALOG };

protected:
	virtual BOOL OnInitDialog() override;
	afx_msg void OnDestroy();
	afx_msg void OnPaint();
	afx_msg void OnTimer(UINT_PTR id_event);
	DECLARE_MESSAGE_MAP()

private:
	void Refresh();
	void UpdateCaption(bool captured, const RECT& source_rect);

	McCaptureTarget	target_;		// 記録対象
	BOOL			draw_cursor_;	// マウスポインタも描く（録画の設定に合わせる）
	CRect			picture_rect_;	// 画像を描く場所（クライアント座標。左上だけ使う）
	HBITMAP			bitmap_ = nullptr;	// 表示中の画像
	CSize			bitmap_size_;
	CString			caption_;		// 今出しているタイトル（変わったときだけ書き換える）
};

#endif  // MOTIONCAPTURE_SOURCE_SAMPLE_CAPT_AREA_DLG_H_
