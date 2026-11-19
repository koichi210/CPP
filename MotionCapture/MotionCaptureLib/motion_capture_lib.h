// motion_capture_lib.h : 画面（範囲・ウィンドウ）と PC の音を AVI ファイルに録画する DLL の C API
//
// 使い方:
//   1. McCreateRecorder で録画1回分のハンドルを作る
//   2. ワーカースレッドで McRecord を呼ぶ（録画が終わるまで戻らない）
//   3. 止めるときは別スレッドから McStopRecord（待たずに戻る。McRecord がファイルを閉じて戻る）
//   4. McRecord から戻ったら McDestroyRecorder
// 録画中でなくても、McCapturePreview で記録対象の今の画面を確認用に撮れる。

#ifndef MOTIONCAPTURE_MOTIONCAPTURELIB_MOTION_CAPTURE_LIB_H_
#define MOTIONCAPTURE_MOTIONCAPTURELIB_MOTION_CAPTURE_LIB_H_

#include <windows.h>

#ifdef MOTIONCAPTURELIB_EXPORTS
#define MC_API __declspec(dllexport)
#else
#define MC_API __declspec(dllimport)
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct McRecorder McRecorder;

// 記録する対象
typedef enum McTargetKind
{
	kMcTargetRect = 0,		// 画面上の範囲（McCaptureTarget::rect）
	kMcTargetWindow = 1,	// ウィンドウ（McCaptureTarget::window）。動かしたら追いかける
} McTargetKind;

typedef struct McCaptureTarget
{
	int		kind;		// McTargetKind
	RECT	rect;		// kMcTargetRect のときの範囲（画面座標）
	HWND	window;		// kMcTargetWindow のときのウィンドウ
} McCaptureTarget;

typedef enum McResult
{
	kMcSuccess = 0,
	kMcErrorInvalidArg,
	kMcErrorFileOpen,
	kMcErrorCreateStream,
	kMcErrorCancelCompress,
	kMcErrorCreateCompressStream,
	kMcErrorCreateBitmap,
	kMcErrorWriteFrame,
	kMcErrorWindowNotFound,		// 記録するウィンドウが閉じられているか、最小化されている
} McResult;

// 録画が終わった理由（McRecord が kMcSuccess のとき）
typedef enum McStopReason
{
	kMcStopByUser = 0,		// McStopRecord で止めた
	kMcStopTimeout,			// 録画時間が経った
	kMcStopWindowClosed,	// 記録していたウィンドウが閉じられた
} McStopReason;

typedef struct McSettings
{
	UINT			struct_size;		// sizeof(McSettings)
	const wchar_t*	file_path;			// 保存先の AVI ファイル
	McCaptureTarget	target;
	UINT			frame_rate;			// 1 以上
	UINT			record_sec;			// 録画時間の上限（秒）
	UINT			capture_per_sec;	// コマ送り = 1秒に画面を取り込む回数（0 なら毎フレーム取り込む）
	UINT			bitmap_bpp;			// 16・24・32
	BOOL			compress;			// 録画を始める前に、圧縮方式の選択ダイアログを出す
	BOOL			resize;				// 録画する画像の大きさを resize_width x resize_height にする
	int				resize_width;
	int				resize_height;
	BOOL			draw_cursor;		// マウスポインタを描き込む
	BOOL			record_audio;		// PC で鳴っている音（既定の再生デバイス）を音声ストリームとして記録する
} McSettings;

typedef struct McRecordInfo
{
	UINT	struct_size;		// sizeof(McRecordInfo)
	int		stop_reason;		// McStopReason
	DWORD	written_frames;		// 書いた映像のフレーム数
	BOOL	audio_recorded;		// 音声ストリームを書いた
	HRESULT	audio_error;		// 音声を頼まれたが記録できなかったときの理由（記録できたら S_OK）
} McRecordInfo;

MC_API McRecorder* WINAPI McCreateRecorder(void);
MC_API void WINAPI McDestroyRecorder(McRecorder* recorder);

// 録画する。録画が終わるまで戻らない（McResult を返す）。info は nullptr でもよい。
// McRecord より前に McStopRecord が呼ばれていたら、圧縮方式は選ばせずにキャンセル扱いにする
MC_API int WINAPI McRecord(McRecorder* recorder, const McSettings* settings, McRecordInfo* info);

// 録画の停止を伝える（どのスレッドからでも呼べる。待たずに戻る）。
// 圧縮方式の選択ダイアログを出している最中なら、キャンセルで閉じる
MC_API void WINAPI McStopRecord(McRecorder* recorder);

// 記録対象の今の位置と大きさ（画面座標）。ウィンドウが閉じられているか最小化されていれば FALSE
MC_API BOOL WINAPI McGetTargetRect(const McCaptureTarget* target, RECT* rect);

// 記録対象の今の画面を、縦横比を保ったまま max_width x max_height に収まる大きさで撮る（確認用）。
// 返したビットマップは呼び出し側が DeleteObject する。撮れなければ nullptr。
// source_rect には撮った範囲（画面座標）を返す（nullptr でもよい）
MC_API HBITMAP WINAPI McCapturePreview(const McCaptureTarget* target, int max_width, int max_height,
	BOOL draw_cursor, RECT* source_rect);

#ifdef __cplusplus
}
#endif

#endif  // MOTIONCAPTURE_MOTIONCAPTURELIB_MOTION_CAPTURE_LIB_H_
