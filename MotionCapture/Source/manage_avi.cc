// manage_avi.cc : 録画用 DLL（MotionCaptureLib）を、ワーカースレッドで動かして結果をダイアログへ知らせる

#include "stdafx.h"
#include "manage_avi.h"

namespace
{
	// RecordOutcome を LPARAM に詰めるときの、音声の失敗を表すビット（下位 8 ビットは McStopReason）
	constexpr LPARAM kAudioFailedBit = 0x100;
}

LPARAM RecordOutcome::ToLParam() const
{
	return (stop_reason & 0xFF) | (audio_failed ? kAudioFailedBit : 0);
}

RecordOutcome RecordOutcome::FromMessage(WPARAM w_param, LPARAM l_param)
{
	RecordOutcome outcome;
	outcome.err = static_cast<McResult>(w_param);
	outcome.stop_reason = static_cast<int>(l_param & 0xFF);
	outcome.audio_failed = (l_param & kAudioFailedBit) != 0;
	return outcome;
}

ManageAvi::ManageAvi()
{
	settings_.struct_size = sizeof(McSettings);
	settings_.target.kind = kMcTargetRect;
	settings_.compress = TRUE;		// 録画を始める前に、圧縮方式を選ばせる
}

ManageAvi::~ManageAvi()
{
	// 通常はダイアログが閉じる前に待ち終わっている。念のため、録画スレッドが終わってから DLL のハンドルを解放する
	StopRecord();
	workers_.WaitAll();
	ReleaseRecorder();
}

/////////////////////////////////////////////////////////////////////////////
// 設定

void ManageAvi::SetSaveFileName(const CString& filename)
{
	save_filename_ = filename;
	save_filename_w_ = CStringW(filename);
}

void ManageAvi::SetCaptureRect(int x, int y, int width, int height)
{
	::SetRect(&settings_.target.rect, x, y, x + width, y + height);
}

void ManageAvi::SetCaptureWindow(HWND window)
{
	settings_.target.window = window;
	settings_.target.kind = (window != nullptr) ? kMcTargetWindow : kMcTargetRect;
}

void ManageAvi::SetFrameRate(UINT frame_rate)
{
	settings_.frame_rate = frame_rate;
}

void ManageAvi::SetRecordSec(UINT record_sec)
{
	settings_.record_sec = record_sec;
}

// コマ送り = 1秒に画面を取り込む回数（0 なら毎フレーム取り込む）
void ManageAvi::SetSkipFrame(UINT skip_frame)
{
	settings_.capture_per_sec = skip_frame;
}

void ManageAvi::SetCaptureQuality(UINT bitmap_bpp)
{
	settings_.bitmap_bpp = bitmap_bpp;
}

void ManageAvi::SetCompress(BOOL compress)
{
	settings_.compress = compress;
}

void ManageAvi::SetResize(BOOL resize, UINT resize_width, UINT resize_height)
{
	settings_.resize = resize;
	if (resize)
	{
		settings_.resize_width = static_cast<int>(resize_width);
		settings_.resize_height = static_cast<int>(resize_height);
	}
}

void ManageAvi::SetRecordMousePoint(BOOL record_mouse_point)
{
	settings_.draw_cursor = record_mouse_point;
}

void ManageAvi::SetRecordAudio(BOOL record_audio)
{
	settings_.record_audio = record_audio;
}

// 録画の結果（kWmAppRecordFinished）の通知先
void ManageAvi::SetNotifyWindow(HWND notify_wnd)
{
	notify_wnd_ = notify_wnd;
}

/////////////////////////////////////////////////////////////////////////////
// 録画の開始・停止

void ManageAvi::StartRecord()
{
	// 前の録画のハンドルは、録画スレッドが終わっていれば解放してよい（呼び出し側は IsExecution で確認済み）
	if (!workers_.IsRunning())
	{
		ReleaseRecorder();
	}
	if (recorder_ != nullptr)
	{
		return;
	}

	recorder_ = ::McCreateRecorder();
	if (recorder_ == nullptr)
	{
		return;
	}

	settings_.struct_size = sizeof(McSettings);
	settings_.file_path = save_filename_w_;

	executing_ = true;
	if (!workers_.Start(RecordThreadProc, this))
	{
		executing_ = false;
		ReleaseRecorder();
	}
}

void ManageAvi::StopRecord()
{
	executing_ = false;

	// 圧縮の選択ダイアログを開いていれば、DLL がキャンセルで閉じる
	if (recorder_ != nullptr)
	{
		::McStopRecord(recorder_);
	}
}

// 録画スレッドはファイルを閉じるまで終わらないので、スレッドの終了を待てばファイルは閉じ終わっている。
// 待っている間もメッセージを処理する（録画スレッドからの結果の通知は、待ち終わる前に届く）
void ManageAvi::WaitForStop()
{
	workers_.WaitAll();
}

BOOL ManageAvi::IsRecording() const
{
	return executing_ ? TRUE : FALSE;
}

// 「記録停止」で executing_ は false になるが、録画スレッドはまだファイルを閉じている途中のことがある。
// そこで次の録画を始めたり終了したりしないよう、スレッドが終わるまでは実行中とみなす
BOOL ManageAvi::IsExecution()
{
	return (executing_ || workers_.IsRunning()) ? TRUE : FALSE;
}

void ManageAvi::ReleaseRecorder()
{
	if (recorder_ != nullptr)
	{
		::McDestroyRecorder(recorder_);
		recorder_ = nullptr;
	}
}

CString ManageAvi::MakeResultMessage(const RecordOutcome& outcome, CString* caption) const
{
	CString msg;
	switch (outcome.err)
	{
	case kMcSuccess:
		if (outcome.stop_reason == kMcStopTimeout)
		{
			*caption = _T("Warning");
			msg = _T("タイムアウトが発生しました。\n記録を停止しファイルを保存しました。");
		}
		else if (outcome.stop_reason == kMcStopWindowClosed)
		{
			*caption = _T("Information");
			msg = _T("記録していたウィンドウが閉じられたため、記録を停止しファイルを保存しました。");
		}
		else
		{
			*caption = _T("Information");
			msg = _T("ファイルを保存しました。");
		}
		if (outcome.audio_failed)
		{
			msg += _T("\n\n音声デバイスを開けなかったため、音声は記録していません。");
		}
		return msg;
	case kMcErrorFileOpen:
		*caption = _T("Error");
		return _T("AVIファイルが開けませんでした。") + save_filename_;
	case kMcErrorCreateStream:
		*caption = _T("Error");
		return _T("Streamが生成できませんでした。");
	case kMcErrorCancelCompress:
		*caption = _T("Error");
		return _T("圧縮設定がキャンセルされました。");
	case kMcErrorCreateCompressStream:
		*caption = _T("Error");
		return _T("圧縮Streamが生成できませんでした。");
	case kMcErrorCreateBitmap:
		*caption = _T("Error");
		return _T("録画用の画像が作成できませんでした。bpp の設定を確認してください。");
	case kMcErrorWriteFrame:
		*caption = _T("Error");
		return _T("AVIファイルに書き込めませんでした。ディスクの空き容量を確認してください。\n") + save_filename_;
	case kMcErrorWindowNotFound:
		*caption = _T("Error");
		return _T("記録するウィンドウが見つかりません。閉じられたか、最小化されています。");
	case kMcErrorInvalidArg:
	default:
		*caption = _T("Error");
		return _T("記録の設定が正しくありません。");
	}
}

/////////////////////////////////////////////////////////////////////////////
// 録画スレッド

UINT ManageAvi::RecordThreadProc(LPVOID param)
{
	ManageAvi* avi = static_cast<ManageAvi*>(param);

	// DLL がファイルを閉じてから戻る
	McRecordInfo info = {};
	info.struct_size = sizeof(McRecordInfo);
	RecordOutcome outcome;
	outcome.err = static_cast<McResult>(::McRecord(avi->recorder_, &avi->settings_, &info));
	outcome.stop_reason = info.stop_reason;
	outcome.audio_failed = avi->settings_.record_audio && outcome.err == kMcSuccess && !info.audio_recorded;

	avi->executing_ = false;

	// メッセージは UI スレッドに出させ、このスレッドはすぐ終わる
	// （ここでメッセージボックスを出すと、閉じるまでスレッドが終われず、アプリの終了で待ちきれないため）
	if (avi->notify_wnd_ != nullptr)
	{
		::PostMessage(avi->notify_wnd_, kWmAppRecordFinished, static_cast<WPARAM>(outcome.err), outcome.ToLParam());
	}

	return TRUE;
}
