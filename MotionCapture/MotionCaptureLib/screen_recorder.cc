// screen_recorder.cc : 画面（範囲・ウィンドウ）と PC の音を AVI ファイルに録画する

#include "screen_recorder.h"

#include <algorithm>
#include <memory>
#include <vector>

#include "audio_loopback.h"
#include "capture_target.h"

#pragma comment(lib, "vfw32.lib")

ScreenRecorder::~ScreenRecorder()
{
	ReleaseAvi();
}

/////////////////////////////////////////////////////////////////////////////
// 録画の停止

void ScreenRecorder::Stop()
{
	stop_requested_ = true;

	// 圧縮の選択ダイアログを開いたままだと録画スレッドが終われないので、キャンセルで閉じる
	CancelCompressorChoose();
}

// 圧縮の選択ダイアログ（親なしで録画スレッドが出す）が開いていれば、キャンセルで閉じる
void ScreenRecorder::CancelCompressorChoose()
{
	const DWORD thread_id = choosing_thread_id_;
	if (thread_id == 0)
	{
		return;
	}

	::EnumThreadWindows(thread_id, [](HWND hwnd, LPARAM /*l_param*/) -> BOOL
	{
		// スレッド ID は使い回されるので、念のため自分のプロセスのダイアログだけにする
		DWORD process_id = 0;
		::GetWindowThreadProcessId(hwnd, &process_id);
		wchar_t class_name[16];
		if (process_id == ::GetCurrentProcessId()
			&& ::GetClassNameW(hwnd, class_name, _countof(class_name)) > 0
			&& wcscmp(class_name, L"#32770") == 0)
		{
			::PostMessageW(hwnd, WM_COMMAND, IDCANCEL, 0);
		}
		return TRUE;
	}, 0);
}

/////////////////////////////////////////////////////////////////////////////
// 録画

McResult ScreenRecorder::Record(const McSettings& settings, McRecordInfo* info)
{
	*info = {};
	info->struct_size = sizeof(McRecordInfo);
	info->stop_reason = kMcStopByUser;
	info->audio_error = S_OK;

	settings_ = settings;
	file_path_ = settings.file_path;
	settings_.file_path = nullptr;	// 呼び出し元の文字列は、戻った後は使わない
	skip_frame_ms_ = (settings_.capture_per_sec > 0) ? 1000 / settings_.capture_per_sec : 0;

	// ウィンドウを記録するときは、録画の間ずっとこのスレッドを物理ピクセルで扱う
	ScopedTargetDpi dpi(settings_.target);
	if (!GetTargetRect(settings_.target, dpi, &first_rect_))
	{
		return (settings_.target.kind == kMcTargetWindow) ? kMcErrorWindowNotFound : kMcErrorInvalidArg;
	}

	::AVIFileInit();

	InitAviStreamInfo();
	InitBitmapInfo();

	// 圧縮方式は、保存先のファイルを作る前に選ばせる。キャンセル（停止によるものも含む）なら
	// 保存先には触らない（無ければ作らず、既存のファイルも切り詰めない）
	COMPVARS cv = {};
	McResult err = ChooseCompressor(&cv) ? kMcSuccess : kMcErrorCancelCompress;

	// 音声。開けなくても映像だけは録画する（理由は info->audio_error で返す）
	HRESULT com_hr = E_FAIL;
	std::unique_ptr<AudioLoopback> audio;
	if (err == kMcSuccess && settings_.record_audio)
	{
		com_hr = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		audio = std::make_unique<AudioLoopback>();
		const HRESULT hr = audio->Open();
		if (FAILED(hr))
		{
			info->audio_error = hr;
			audio.reset();
		}
	}

	bool created_file = false;
	if (err == kMcSuccess)
	{
		// 録画が成立しなかったときに消してよいのは、この録画で新しく作ったファイルだけ
		created_file = ::GetFileAttributesW(file_path_.c_str()) == INVALID_FILE_ATTRIBUTES;
		err = CreateAviFile(audio.get());
		if (err == kMcSuccess)
		{
			err = SetStreamFormat(cv);
		}
		if (settings_.compress)
		{
			::ICCompressorFree(&cv);
		}
	}

	if (err == kMcSuccess)
	{
		err = RecordFrames(dpi, audio.get(), info);
	}

	// AVI ファイルはヘッダーと索引を閉じるときに書くので、戻る前に閉じる
	audio.reset();
	ReleaseAvi();
	::AVIFileExit();
	if (SUCCEEDED(com_hr))
	{
		::CoUninitialize();
	}

	// ストリームが作れなかったなどで1フレームも書けなかったら、この録画で作った（中身のない）ファイルは消す
	if (created_file && info->written_frames == 0)
	{
		::DeleteFileW(file_path_.c_str());
	}

	return err;
}

void ScreenRecorder::InitAviStreamInfo()
{
	// 録画する画像の大きさ。リサイズするときは縮小・拡大した後の大きさになる
	if (settings_.resize)
	{
		frame_size_ = SIZE{ settings_.resize_width, settings_.resize_height };
	}
	else
	{
		frame_size_ = SIZE{ first_rect_.right - first_rect_.left, first_rect_.bottom - first_rect_.top };
	}

	avi_stream_info_ = {};
	avi_stream_info_.fccType = streamtypeVIDEO;
	avi_stream_info_.fccHandler = comptypeDIB;
	avi_stream_info_.dwScale = 1;										// dwRate / dwScale がフレームレートになる
	avi_stream_info_.dwRate = settings_.frame_rate;
	avi_stream_info_.dwLength = settings_.record_sec * settings_.frame_rate;	// 録画時間(秒) = Length / FrameRate
	avi_stream_info_.dwQuality = static_cast<DWORD>(-1);				// ドライバーの既定値
	::SetRect(&avi_stream_info_.rcFrame, 0, 0, frame_size_.cx, frame_size_.cy);
}

void ScreenRecorder::InitBitmapInfo()
{
	bitmap_info_ = {};
	BITMAPINFOHEADER& header = bitmap_info_.bmiHeader;
	header.biSize = sizeof(BITMAPINFOHEADER);
	header.biWidth = frame_size_.cx;
	header.biHeight = frame_size_.cy;
	header.biPlanes = 1;
	header.biBitCount = static_cast<WORD>(settings_.bitmap_bpp);
	header.biCompression = BI_RGB;	// BI_JPEG は指定できなかった

	// 1行は 4 バイト境界にそろえる（bpp が 0 なら 0 になる。BI_RGB なら 0 でよい）
	header.biSizeImage = header.biHeight * ((header.biWidth * settings_.bitmap_bpp + 31) / 32) * 4;
}

// 圧縮方式を選ばせる（圧縮しないときは何もしない）。選ばれたら true で、cv は呼び出し側が ICCompressorFree する
bool ScreenRecorder::ChooseCompressor(COMPVARS* cv)
{
	if (!settings_.compress)
	{
		return true;
	}

	*cv = {};
	cv->cbSize = sizeof(COMPVARS);
	cv->dwFlags = ICMF_COMPVARS_VALID;
	cv->fccHandler = comptypeDIB;
	cv->lQ = ICQUALITY_DEFAULT;

	// 選んでいる間に停止されたら Stop がダイアログを閉じられるよう、このスレッドを覚えておく。
	// 覚える前に停止されていたら、ダイアログを出さずにキャンセル扱いにする
	choosing_thread_id_ = ::GetCurrentThreadId();
	const BOOL chosen = !stopped()
		&& ICCompressorChoose(nullptr, ICMF_CHOOSE_DATARATE | ICMF_CHOOSE_KEYFRAME, &bitmap_info_, nullptr, cv, nullptr);
	choosing_thread_id_ = 0;
	return chosen ? true : false;
}

// audio が nullptr でなければ、音声ストリームも作る
McResult ScreenRecorder::CreateAviFile(const AudioLoopback* audio)
{
	if (AVIERR_OK != ::AVIFileOpenW(&avi_file_, file_path_.c_str(), OF_CREATE | OF_WRITE, nullptr))
	{
		return kMcErrorFileOpen;
	}

	if (AVIERR_OK != ::AVIFileCreateStreamW(avi_file_, &avi_stream_, &avi_stream_info_))
	{
		return kMcErrorCreateStream;
	}

	if (audio != nullptr)
	{
		// PCM は 1 サンプル（全チャンネル分）を 1 単位として数える
		const WAVEFORMATEX& format = audio->output_format();
		AVISTREAMINFOW audio_info = {};
		audio_info.fccType = streamtypeAUDIO;
		audio_info.dwScale = format.nBlockAlign;
		audio_info.dwRate = format.nAvgBytesPerSec;
		audio_info.dwSampleSize = format.nBlockAlign;
		audio_info.dwQuality = static_cast<DWORD>(-1);
		if (AVIERR_OK != ::AVIFileCreateStreamW(avi_file_, &audio_stream_, &audio_info)
			|| AVIERR_OK != ::AVIStreamSetFormat(audio_stream_, 0, const_cast<WAVEFORMATEX*>(&format), sizeof(WAVEFORMATEX)))
		{
			return kMcErrorCreateStream;
		}
	}

	return kMcSuccess;
}

// cv は ChooseCompressor で選んだ圧縮方式（圧縮しないときは使わない）
McResult ScreenRecorder::SetStreamFormat(const COMPVARS& cv)
{
	compress_avi_stream_ = nullptr;
	if (!settings_.compress)
	{
		::AVIStreamSetFormat(avi_stream_, 0, &bitmap_info_, sizeof(BITMAPINFO));
		return kMcSuccess;
	}

	avi_stream_info_.fccHandler = cv.fccHandler;

	AVICOMPRESSOPTIONS opt;
	opt.fccType = streamtypeVIDEO;
	opt.fccHandler = cv.fccHandler;
	opt.dwKeyFrameEvery = cv.lKey;
	opt.dwQuality = cv.lQ;
	opt.dwBytesPerSecond = cv.lDataRate;
	opt.dwFlags = (cv.lDataRate > 0 ? AVICOMPRESSF_DATARATE  : 0)
				| (cv.lKey      > 0 ? AVICOMPRESSF_KEYFRAMES : 0);
	opt.lpFormat = nullptr;
	opt.cbFormat = 0;
	opt.lpParms = cv.lpState;
	opt.cbParms = cv.cbState;
	opt.dwInterleaveEvery = 0;

	// opt は cv.lpState を指しているので、cv はストリームを作った後に呼び出し側で解放する
	HRESULT hr = ::AVIMakeCompressedStream(&compress_avi_stream_, avi_stream_, &opt, nullptr);
	if (AVIERR_OK != hr)
	{
		return kMcErrorCreateCompressStream;
	}
	::AVIStreamSetFormat(compress_avi_stream_, 0, &bitmap_info_, sizeof(BITMAPINFO));

	return kMcSuccess;
}

McResult ScreenRecorder::RecordFrames(const ScopedTargetDpi& dpi, AudioLoopback* audio, McRecordInfo* info)
{
	// 1フレーム分の画像（大きさは frame_size_）。
	// bpp が BI_RGB で使えない値（0 や 2 など）だと作れず pv_bits が nullptr になるので、書かずに終わる
	LPVOID pv_bits = nullptr;
	HBITMAP mem_bitmap = ::CreateDIBSection(nullptr, &bitmap_info_, DIB_RGB_COLORS, &pv_bits, nullptr, 0);
	if (mem_bitmap == nullptr || pv_bits == nullptr)
	{
		if (mem_bitmap != nullptr)
		{
			::DeleteObject(mem_bitmap);
		}
		return kMcErrorCreateBitmap;
	}

	HDC mem_dc = ::CreateCompatibleDC(nullptr);
	HBITMAP old_bitmap = static_cast<HBITMAP>(::SelectObject(mem_dc, mem_bitmap));
	HDC dc_screen = ::GetDC(nullptr);

	const McCaptureTarget& target = settings_.target;
	const bool is_window = (target.kind == kMcTargetWindow);
	const BITMAPINFOHEADER& header = bitmap_info_.bmiHeader;
	PAVISTREAM stream = settings_.compress ? compress_avi_stream_ : avi_stream_;

	// フレーム番号 n は録画開始から n / FPS 秒の画面にする（再生すると実際の時間と同じ速さになる）。
	// 音声も同じ時刻を 0 秒にする
	LARGE_INTEGER start_qpc;
	::QueryPerformanceCounter(&start_qpc);
	const ULONGLONG start_ms = ::GetTickCount64();
	if (audio != nullptr)
	{
		const HRESULT hr = audio->Start(start_qpc.QuadPart);
		if (FAILED(hr))
		{
			info->audio_error = hr;		// 音声ストリームは無音で埋める
		}
		info->audio_recorded = SUCCEEDED(hr);
	}

	const auto elapsed_ms = [start_ms]() { return ::GetTickCount64() - start_ms; };
	const auto frame_time_ms = [this](DWORD n) { return static_cast<ULONGLONG>(n) * 1000 / settings_.frame_rate; };
	ULONGLONG next_capture_ms = 0;	// 次に画面を取り込むフレームの時刻（録画開始からのミリ秒）

	// ファイルを作った以上は、すぐ止められても最初の1フレームは書く（フレームのない AVI を残さない）
	McResult err = kMcSuccess;
	DWORD frame_no = 0;
	bool window_closed = false;
	while (err == kMcSuccess && (frame_no == 0 || (frame_no < avi_stream_info_.dwLength && !stopped())))
	{
		// このフレームの時刻まで待つ
		const ULONGLONG frame_ms = frame_time_ms(frame_no);
		const ULONGLONG now_ms = elapsed_ms();
		if (now_ms < frame_ms)
		{
			::Sleep(static_cast<DWORD>(frame_ms - now_ms));
		}

		// 記録対象を取り込む。コマ送りの指定があれば、その間隔が経つまでは前の画像をもう一度書く。
		// ウィンドウが最小化されている間は、最後に写した画像のままにする
		if (frame_no == 0 || frame_ms >= next_capture_ms)
		{
			RECT src = first_rect_;		// 最初のフレームは、録画を始めるときに調べた範囲
			if (frame_no == 0 || GetTargetRect(target, dpi, &src))
			{
				// ウィンドウは録画中に大きさが変わることがあるので、ゆがめずに収める
				// （縮小で色が崩れないよう、間引きで縮める。HALFTONE はきれいだが毎フレームには重い）
				CopyScreenArea(mem_dc, frame_size_, dc_screen, src, is_window, settings_.draw_cursor != FALSE, COLORONCOLOR);
			}
			else if (is_window && !::IsWindow(target.window))
			{
				window_closed = true;
				break;
			}
			next_capture_ms = frame_ms + skip_frame_ms_;
		}

		// 取り込みや書き込みが間に合わず、次のフレームの表示時間も過ぎていたら、その分も同じ画像で埋める
		// （詰めて書くと、再生したときに実際より速くなる）
		do
		{
			// ディスクがいっぱいなどで書けなければ、そこで止めてエラーにする（「保存しました」とは出さない）
			if (AVIERR_OK != ::AVIStreamWrite(stream, frame_no, 1, pv_bits, header.biSizeImage, AVIIF_KEYFRAME, nullptr, nullptr))
			{
				err = kMcErrorWriteFrame;
				break;
			}
			frame_no++;
		} while (frame_no < avi_stream_info_.dwLength && frame_time_ms(frame_no + 1) <= elapsed_ms() && !stopped());

		if (err == kMcSuccess && audio != nullptr)
		{
			err = WriteAudio(audio, false, frame_no);
		}
	}

	// 残りの音を書き、映像の長さまで無音で埋める
	if (err == kMcSuccess && audio != nullptr)
	{
		err = WriteAudio(audio, true, frame_no);
	}
	if (audio != nullptr)
	{
		audio->Stop();
	}

	::SelectObject(mem_dc, old_bitmap);
	::DeleteObject(mem_bitmap);
	::DeleteDC(mem_dc);
	::ReleaseDC(nullptr, dc_screen);

	info->written_frames = frame_no;
	if (window_closed)
	{
		info->stop_reason = kMcStopWindowClosed;
	}
	else if (!stopped())
	{
		info->stop_reason = kMcStopTimeout;
	}
	return err;
}

// 届いている音を音声ストリームに書く。映像を書いた長さ（video_frames）より先の分は、次に回す
// （録画が重くて映像が実際の時間より遅れても、音声だけが先に進まないように）。
// finish なら、映像の長さまで無音で埋める（長ければ後ろを切る）
McResult ScreenRecorder::WriteAudio(AudioLoopback* audio, bool finish, DWORD video_frames)
{
	// デバイスが外された等で読めなくなっても、録画は続ける（その後は無音になる）
	audio->Read(&pending_audio_);

	const UINT block_align = audio->output_format().nBlockAlign;
	const UINT64 rate = audio->output_format().nSamplesPerSec;
	const UINT64 video_samples = static_cast<UINT64>(video_frames) * rate / settings_.frame_rate;
	if (finish)
	{
		audio->PadTo(video_samples, &pending_audio_);
	}

	const UINT64 written = static_cast<UINT64>(audio_samples_written_);
	const UINT64 room = (video_samples > written) ? video_samples - written : 0;
	const size_t bytes = static_cast<size_t>((std::min)(static_cast<UINT64>(pending_audio_.size() / block_align), room) * block_align);
	if (bytes == 0)
	{
		return kMcSuccess;
	}

	const LONG samples = static_cast<LONG>(bytes / block_align);
	if (AVIERR_OK != ::AVIStreamWrite(audio_stream_, audio_samples_written_, samples,
		pending_audio_.data(), static_cast<LONG>(bytes), 0, nullptr, nullptr))
	{
		return kMcErrorWriteFrame;
	}
	audio_samples_written_ += samples;
	pending_audio_.erase(pending_audio_.begin(), pending_audio_.begin() + bytes);
	return kMcSuccess;
}

void ScreenRecorder::ReleaseAvi()
{
	if (audio_stream_)
	{
		::AVIStreamRelease(audio_stream_);
		audio_stream_ = nullptr;
	}

	if (avi_stream_)
	{
		::AVIStreamRelease(avi_stream_);
		avi_stream_ = nullptr;
	}

	if (compress_avi_stream_)
	{
		::AVIStreamRelease(compress_avi_stream_);
		compress_avi_stream_ = nullptr;
	}

	if (avi_file_)
	{
		::AVIFileRelease(avi_file_);
		avi_file_ = nullptr;
	}
}
