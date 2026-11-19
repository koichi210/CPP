// audio_loopback.h : PC で鳴っている音（既定の再生デバイス）を WASAPI のループバックで取り込む

#ifndef MOTIONCAPTURE_MOTIONCAPTURELIB_AUDIO_LOOPBACK_H_
#define MOTIONCAPTURE_MOTIONCAPTURELIB_AUDIO_LOOPBACK_H_

#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <vector>

// 取り込んだ音は 16bit PCM（2ch まで）にして返す。AVI の音声ストリームとしてどのプレイヤーでも再生できる形。
// 何も鳴っていない間、ループバックはデータを返さないので、その分は時刻から計算して無音で埋める
// （埋めないと、音が鳴るたびに映像より前へずれていく）。
//
// 呼び出すスレッドで COM を初期化しておくこと。Open → Start → Read（繰り返し）→ Stop の順に、同じスレッドで呼ぶ。
// バッファは 2 秒分なので、Read は 2 秒より短い間隔で呼ぶ
class AudioLoopback
{
public:
	AudioLoopback() = default;
	~AudioLoopback();

	AudioLoopback(const AudioLoopback&) = delete;
	AudioLoopback& operator=(const AudioLoopback&) = delete;

	HRESULT Open();
	const WAVEFORMATEX& output_format() const { return output_format_; }

	// start_qpc は録画を始めた時刻（QueryPerformanceCounter の値）。この時刻を音声の 0 秒にする
	HRESULT Start(LONGLONG start_qpc);
	void Stop();

	// 届いている音を 16bit PCM にして out の後ろに足す（無音の間は 0 で埋める）
	HRESULT Read(std::vector<BYTE>* out);

	// 書いた長さを frames（サンプル数）までそろえる（録画を終えるとき、映像の長さまで無音で埋める）
	void PadTo(UINT64 frames, std::vector<BYTE>* out);

	UINT64 frames_out() const { return frames_out_; }

private:
	enum class SampleKind
	{
		kFloat32,
		kInt16,
		kInt24,
		kInt32,
	};

	void AppendSilence(UINT64 frames, std::vector<BYTE>* out);
	void AppendConverted(const BYTE* data, UINT32 frames, std::vector<BYTE>* out);
	LONGLONG QpcTo100ns(LONGLONG qpc) const;

	Microsoft::WRL::ComPtr<IMMDevice> device_;
	Microsoft::WRL::ComPtr<IAudioClient> audio_client_;
	Microsoft::WRL::ComPtr<IAudioCaptureClient> capture_client_;
	WAVEFORMATEX* mix_format_ = nullptr;	// デバイスが混ぜている形式（CoTaskMemFree で解放する）
	WAVEFORMATEX output_format_ = {};
	SampleKind sample_kind_ = SampleKind::kFloat32;
	bool started_ = false;

	LONGLONG qpc_frequency_ = 0;
	LONGLONG start_100ns_ = 0;		// 録画を始めた時刻（100ns 単位）
	UINT64 frames_out_ = 0;			// 書いたサンプル数（無音で埋めた分も含む）
};

#endif  // MOTIONCAPTURE_MOTIONCAPTURELIB_AUDIO_LOOPBACK_H_
