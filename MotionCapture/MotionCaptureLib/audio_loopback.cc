// audio_loopback.cc : PC で鳴っている音（既定の再生デバイス）を WASAPI のループバックで取り込む

#include "audio_loopback.h"

#include <ks.h>
#include <ksmedia.h>

#include <algorithm>
#include <cmath>

namespace
{
	// ループバックのバッファの長さ（100ns 単位）
	constexpr REFERENCE_TIME kBufferDuration = 2 * 10000000LL;

	// 届いた音の時刻が、書いた長さよりこれ以上先なら、その間は無音だったとして埋める（秒の分母。1/20 秒 = 50ms）
	constexpr UINT kGapToleranceDivisor = 20;

	INT16 ClampToInt16(double value)
	{
		const double scaled = std::round(value * 32767.0);
		return static_cast<INT16>((std::max)(-32768.0, (std::min)(32767.0, scaled)));
	}
}

AudioLoopback::~AudioLoopback()
{
	Stop();
	if (mix_format_ != nullptr)
	{
		::CoTaskMemFree(mix_format_);
	}
}

HRESULT AudioLoopback::Open()
{
	Microsoft::WRL::ComPtr<IMMDeviceEnumerator> enumerator;
	HRESULT hr = ::CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator));
	if (FAILED(hr))
	{
		return hr;
	}

	// ループバックは「再生」デバイスに対して開く
	hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device_);
	if (FAILED(hr))
	{
		return hr;
	}

	hr = device_->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(audio_client_.GetAddressOf()));
	if (FAILED(hr))
	{
		return hr;
	}

	hr = audio_client_->GetMixFormat(&mix_format_);
	if (FAILED(hr))
	{
		return hr;
	}

	// 共有モードのループバックは、デバイスが混ぜている形式のままでしか受け取れないので、自前で 16bit にする
	WORD tag = mix_format_->wFormatTag;
	if (tag == WAVE_FORMAT_EXTENSIBLE && mix_format_->cbSize >= sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX))
	{
		const auto* extensible = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(mix_format_);
		if (IsEqualGUID(extensible->SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT))
		{
			tag = WAVE_FORMAT_IEEE_FLOAT;
		}
		else if (IsEqualGUID(extensible->SubFormat, KSDATAFORMAT_SUBTYPE_PCM))
		{
			tag = WAVE_FORMAT_PCM;
		}
	}

	const WORD bits = mix_format_->wBitsPerSample;
	if (tag == WAVE_FORMAT_IEEE_FLOAT && bits == 32)
	{
		sample_kind_ = SampleKind::kFloat32;
	}
	else if (tag == WAVE_FORMAT_PCM && bits == 16)
	{
		sample_kind_ = SampleKind::kInt16;
	}
	else if (tag == WAVE_FORMAT_PCM && bits == 24)
	{
		sample_kind_ = SampleKind::kInt24;
	}
	else if (tag == WAVE_FORMAT_PCM && bits == 32)
	{
		sample_kind_ = SampleKind::kInt32;
	}
	else
	{
		return AUDCLNT_E_UNSUPPORTED_FORMAT;
	}

	// 5.1ch などは、前の左右（先頭の 2ch）だけを残す
	output_format_ = {};
	output_format_.wFormatTag = WAVE_FORMAT_PCM;
	output_format_.nChannels = static_cast<WORD>((std::min)(mix_format_->nChannels, static_cast<WORD>(2)));
	output_format_.nSamplesPerSec = mix_format_->nSamplesPerSec;
	output_format_.wBitsPerSample = 16;
	output_format_.nBlockAlign = static_cast<WORD>(output_format_.nChannels * output_format_.wBitsPerSample / 8);
	output_format_.nAvgBytesPerSec = output_format_.nSamplesPerSec * output_format_.nBlockAlign;
	output_format_.cbSize = 0;

	hr = audio_client_->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, kBufferDuration, 0, mix_format_, nullptr);
	if (FAILED(hr))
	{
		return hr;
	}

	return audio_client_->GetService(IID_PPV_ARGS(&capture_client_));
}

HRESULT AudioLoopback::Start(LONGLONG start_qpc)
{
	LARGE_INTEGER frequency;
	::QueryPerformanceFrequency(&frequency);
	qpc_frequency_ = frequency.QuadPart;
	start_100ns_ = QpcTo100ns(start_qpc);
	frames_out_ = 0;

	const HRESULT hr = audio_client_->Start();
	started_ = SUCCEEDED(hr);
	return hr;
}

void AudioLoopback::Stop()
{
	if (started_)
	{
		audio_client_->Stop();
		started_ = false;
	}
}

HRESULT AudioLoopback::Read(std::vector<BYTE>* out)
{
	const UINT64 rate = output_format_.nSamplesPerSec;
	UINT32 packet_frames = 0;
	HRESULT hr;
	while (SUCCEEDED(hr = capture_client_->GetNextPacketSize(&packet_frames)) && packet_frames > 0)
	{
		BYTE* data = nullptr;
		UINT32 frames = 0;
		DWORD flags = 0;
		UINT64 qpc_position = 0;	// このパケットの先頭の音が鳴った時刻（100ns 単位）
		hr = capture_client_->GetBuffer(&data, &frames, &flags, nullptr, &qpc_position);
		if (FAILED(hr))
		{
			return hr;
		}

		const LONGLONG offset_100ns = static_cast<LONGLONG>(qpc_position) - start_100ns_;
		if (qpc_position != 0 && offset_100ns < 0)
		{
			// 録画を始める前の音は使わない
		}
		else
		{
			// 届いた音の時刻と、書いた長さを比べる。
			// 何も鳴っていなかった間はパケットが来ないので、届いた音の時刻まで無音で埋める。
			// 逆に、書いた長さのほうが先に進んでいたら、重なる分は捨てる（音声が映像より長くなっていかないように）
			UINT32 skip = 0;
			if (qpc_position != 0)
			{
				const UINT64 expected = static_cast<UINT64>(offset_100ns) * rate / 10000000;
				const UINT64 tolerance = rate / kGapToleranceDivisor;
				if (expected > frames_out_ + tolerance)
				{
					AppendSilence(expected - frames_out_, out);
				}
				else if (expected + tolerance < frames_out_)
				{
					skip = static_cast<UINT32>((std::min)(static_cast<UINT64>(frames), frames_out_ - expected));
				}
			}

			if (skip < frames)
			{
				if (flags & AUDCLNT_BUFFERFLAGS_SILENT)
				{
					AppendSilence(frames - skip, out);
				}
				else
				{
					AppendConverted(data + static_cast<size_t>(skip) * mix_format_->nBlockAlign, frames - skip, out);
				}
			}
		}

		hr = capture_client_->ReleaseBuffer(frames);
		if (FAILED(hr))
		{
			return hr;
		}
	}
	return hr;
}

void AudioLoopback::PadTo(UINT64 frames, std::vector<BYTE>* out)
{
	if (frames > frames_out_)
	{
		AppendSilence(frames - frames_out_, out);
	}
}

void AudioLoopback::AppendSilence(UINT64 frames, std::vector<BYTE>* out)
{
	out->insert(out->end(), static_cast<size_t>(frames * output_format_.nBlockAlign), 0);
	frames_out_ += frames;
}

void AudioLoopback::AppendConverted(const BYTE* data, UINT32 frames, std::vector<BYTE>* out)
{
	const UINT in_bytes = mix_format_->wBitsPerSample / 8;
	const UINT out_channels = output_format_.nChannels;

	const size_t start = out->size();
	out->resize(start + static_cast<size_t>(frames) * output_format_.nBlockAlign);
	INT16* dst = reinterpret_cast<INT16*>(out->data() + start);

	for (UINT32 frame = 0; frame < frames; frame++)
	{
		const BYTE* src_frame = data + static_cast<size_t>(frame) * mix_format_->nBlockAlign;
		for (UINT ch = 0; ch < out_channels; ch++)
		{
			const BYTE* sample = src_frame + static_cast<size_t>(ch) * in_bytes;
			INT16 value = 0;
			switch (sample_kind_)
			{
			case SampleKind::kFloat32:
			{
				float f;
				memcpy(&f, sample, sizeof(f));
				value = ClampToInt16(f);
				break;
			}
			case SampleKind::kInt16:
				memcpy(&value, sample, sizeof(value));
				break;
			case SampleKind::kInt24:
				// リトルエンディアンの上位 2 バイト
				value = static_cast<INT16>(sample[1] | (sample[2] << 8));
				break;
			case SampleKind::kInt32:
			{
				INT32 v;
				memcpy(&v, sample, sizeof(v));
				value = static_cast<INT16>(v >> 16);
				break;
			}
			}
			*dst++ = value;
		}
	}
	frames_out_ += frames;
}

LONGLONG AudioLoopback::QpcTo100ns(LONGLONG qpc) const
{
	// qpc * 10^7 / frequency は桁あふれしうるので、秒と端数に分けて計算する
	const LONGLONG seconds = qpc / qpc_frequency_;
	const LONGLONG remainder = qpc % qpc_frequency_;
	return seconds * 10000000 + remainder * 10000000 / qpc_frequency_;
}
