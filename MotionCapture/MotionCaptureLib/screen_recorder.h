// screen_recorder.h : 画面（範囲・ウィンドウ）と PC の音を AVI ファイルに録画する

#ifndef MOTIONCAPTURE_MOTIONCAPTURELIB_SCREEN_RECORDER_H_
#define MOTIONCAPTURE_MOTIONCAPTURELIB_SCREEN_RECORDER_H_

#include <windows.h>
#include <vfw.h>

#include <atomic>
#include <string>
#include <vector>

#include "motion_capture_lib.h"

class AudioLoopback;
class ScopedTargetDpi;

// 録画1回分。Record は録画が終わるまで戻らないので、ワーカースレッドで呼ぶ。
// Stop だけは別のスレッドから呼んでよい
class ScreenRecorder
{
public:
	ScreenRecorder() = default;
	~ScreenRecorder();

	ScreenRecorder(const ScreenRecorder&) = delete;
	ScreenRecorder& operator=(const ScreenRecorder&) = delete;

	McResult Record(const McSettings& settings, McRecordInfo* info);
	void Stop();

private:
	bool stopped() const { return stop_requested_; }
	void CancelCompressorChoose();

	void InitAviStreamInfo();
	void InitBitmapInfo();
	bool ChooseCompressor(COMPVARS* cv);
	McResult CreateAviFile(const AudioLoopback* audio);
	McResult SetStreamFormat(const COMPVARS& cv);
	McResult RecordFrames(const ScopedTargetDpi& dpi, AudioLoopback* audio, McRecordInfo* info);
	McResult WriteAudio(AudioLoopback* audio, bool finish, DWORD video_frames);
	void ReleaseAvi();

	// Stop（別スレッド）と録画スレッドの両方から読み書きする
	std::atomic<bool> stop_requested_{ false };
	// 圧縮の選択ダイアログを出している録画スレッドの ID（出していないときは 0）
	std::atomic<DWORD> choosing_thread_id_{ 0 };

	// 設定
	McSettings	settings_ = {};
	std::wstring file_path_;
	RECT		first_rect_ = {};		// 録画を始めたときの記録対象の範囲（画面座標）
	SIZE		frame_size_ = {};		// AVI の1フレームの大きさ（リサイズするときはリサイズ後の大きさ）
	UINT		skip_frame_ms_ = 0;		// 画面を取り込む間隔（ミリ秒。0 なら毎フレーム取り込む）

	// 録画中に使う
	AVISTREAMINFOW	avi_stream_info_ = {};
	BITMAPINFO		bitmap_info_ = {};
	PAVIFILE		avi_file_ = nullptr;
	PAVISTREAM		avi_stream_ = nullptr;
	PAVISTREAM		compress_avi_stream_ = nullptr;
	PAVISTREAM		audio_stream_ = nullptr;
	LONG			audio_samples_written_ = 0;
	std::vector<BYTE>	pending_audio_;			// 取り込んだが、まだ書いていない音（16bit PCM）
};

#endif  // MOTIONCAPTURE_MOTIONCAPTURELIB_SCREEN_RECORDER_H_
