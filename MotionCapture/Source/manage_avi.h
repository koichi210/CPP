// manage_avi.h : 録画用 DLL（MotionCaptureLib）を、ワーカースレッドで動かして結果をダイアログへ知らせる

#ifndef MOTIONCAPTURE_SOURCE_MANAGE_AVI_H_
#define MOTIONCAPTURE_SOURCE_MANAGE_AVI_H_

#include <atomic>

#include "motion_capture_lib.h"
#include "worker_threads.h"

// 録画スレッドが AVI ファイルを閉じ終えたときに、通知先ウィンドウへ送る
// WPARAM: McResult、LPARAM: RecordOutcome::ToLParam
constexpr UINT kWmAppRecordFinished = WM_APP + 1;

// 録画の結果（kWmAppRecordFinished で受け取る）
struct RecordOutcome
{
	McResult	err = kMcSuccess;
	int			stop_reason = kMcStopByUser;	// McStopReason
	bool		audio_failed = false;			// 音声を頼まれたが記録できなかった

	LPARAM ToLParam() const;
	static RecordOutcome FromMessage(WPARAM w_param, LPARAM l_param);
};

class ManageAvi
{
public:
	ManageAvi();
	~ManageAvi();

	// 録画前に呼び出し側が設定する
	void SetSaveFileName(const CString& filename);
	void SetCaptureRect(int x, int y, int width, int height);
	void SetCaptureWindow(HWND window);		// nullptr なら SetCaptureRect の範囲を記録する
	void SetFrameRate(UINT frame_rate);
	void SetRecordSec(UINT record_sec);
	void SetSkipFrame(UINT skip_frame);
	void SetCaptureQuality(UINT bitmap_bpp);
	void SetCompress(BOOL compress);
	void SetResize(BOOL resize, UINT resize_width, UINT resize_height);
	void SetRecordMousePoint(BOOL record_mouse_point);
	void SetRecordAudio(BOOL record_audio);
	void SetNotifyWindow(HWND notify_wnd);

	// 録画は別スレッドで行う
	void StartRecord();
	void StopRecord();		// 停止を伝えるだけで、待たない
	void WaitForStop();		// 録画スレッドが AVI ファイルを閉じ終わるまで待つ（先に StopRecord を呼ぶこと）
	BOOL IsRecording() const;	// 録画中（圧縮の選択中も含む）
	BOOL IsExecution();		// 録画中、または停止後にファイルを閉じている途中

	// 録画の結果を、画面に出すメッセージにする
	CString MakeResultMessage(const RecordOutcome& outcome, CString* caption) const;

private:
	static UINT RecordThreadProc(LPVOID param);
	void ReleaseRecorder();

	// 録画スレッドと UI スレッドの両方から読み書きする
	std::atomic<bool> executing_{ false };
	WorkerThreads workers_;
	HWND notify_wnd_ = nullptr;

	// 録画1回分の DLL のハンドル。録画スレッドが終わってから解放する
	McRecorder* recorder_ = nullptr;

	// 設定
	CString		save_filename_;
	CStringW	save_filename_w_;		// DLL に渡す（DLL は Unicode）
	McSettings	settings_ = {};
};

#endif  // MOTIONCAPTURE_SOURCE_MANAGE_AVI_H_
