// Dear ImGui のスライダーで図形を動かすサンプル
//
//   ・縦スライダー（VSliderScalar）: 頂点の数と大きさ
//   ・横スライダー（SliderInt）     : アニメーションのフレーム（何コマ目を表示するか）
//   「再生」にチェックを入れるとフレームが進み、図形が回りながら左右に動く。
//   スライダーをつかめば、好きなコマで止めて見られる。
//
// ライブラリ
//   nupengl（nuget）: freeglut。ウィンドウとマウス・キー入力に使う
//   Dear ImGui v1.91.9b（https://github.com/ocornut/imgui のタグ v1.91.9b）
//     ..\External\imgui に、必要なファイルだけ置いている（ライセンスは LICENSE.txt / MIT）
//     バックエンドは imgui_impl_glut（入力）と imgui_impl_opengl2（描画。glBegin と同じ固定機能パイプライン）
//
// 文字コード
//   ImGui に渡す文字列は UTF-8 でなければならないので u8"" で書く（他のサンプルと同じく、
//   ふつうの "" は /execution-charset:.932 で Shift-JIS になる。ウィンドウタイトルはこちら）

#include <windows.h>
#include <GL/gl.h>
#include <GL/freeglut.h>

#include <cmath>

#include "imgui.h"
#include "imgui_impl_glut.h"
#include "imgui_impl_opengl2.h"

namespace
{
	constexpr double kPi = 3.14159265358979323846;

	// 頂点の数（縦スライダー）
	constexpr int kMinVertexCount = 3;
	constexpr int kMaxVertexCount = 12;

	// 大きさ（縦スライダー。表示領域の半分を 100% とする）
	constexpr int kMinSizePercent = 10;
	constexpr int kMaxSizePercent = 100;

	// 1周のコマ数（横スライダーの上限）
	constexpr int kMinFrameCount = 0;
	constexpr int kMaxFrameCount = 59;

	// 再生中に1コマ進める間隔と、画面を描き直す間隔（ミリ秒）
	constexpr unsigned int kRedrawIntervalMs = 16;
	constexpr int kFrameIntervalMs = 50;

	// 画面の状態（スライダーで書き換える）
	struct SceneState
	{
		int vertex_count = 5;
		int size_percent = 60;
		int current_frame_count = 0;
		bool playing = true;
		int elapsed_ms = 0;		// 前のコマに進めてからの時間
	};

	SceneState scene;

	// 0.0～1.0 の色相を RGB にする（コマごとに色を変える）
	void HueToRgb(float hue, float* r, float* g, float* b)
	{
		ImGui::ColorConvertHSVtoRGB(hue, 0.7f, 1.0f, *r, *g, *b);
	}

	// フレーム番号に応じた位置・角度・色で、正多角形を描く
	void DrawShape(int width, int height)
	{
		glViewport(0, 0, width, height);
		glClearColor(0.12f, 0.14f, 0.17f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);

		// 縦横比を保つ（短い辺を -1～1 にする）
		const double aspect = (height > 0) ? static_cast<double>(width) / height : 1.0;
		glMatrixMode(GL_PROJECTION);
		glLoadIdentity();
		if (aspect >= 1.0)
		{
			glOrtho(-aspect, aspect, -1.0, 1.0, -1.0, 1.0);
		}
		else
		{
			glOrtho(-1.0, 1.0, -1.0 / aspect, 1.0 / aspect, -1.0, 1.0);
		}
		glMatrixMode(GL_MODELVIEW);
		glLoadIdentity();

		// 1周 = kMaxFrameCount + 1 コマ。回転しながら、左右に往復する
		const double phase = static_cast<double>(scene.current_frame_count) / (kMaxFrameCount + 1);
		const double angle_deg = phase * 360.0;
		const double offset_x = 0.5 * std::sin(phase * 2.0 * kPi);
		glTranslated(offset_x, 0.0, 0.0);
		glRotated(angle_deg, 0.0, 0.0, 1.0);

		const double radius = 0.5 * scene.size_percent / 100.0;
		float r, g, b;
		HueToRgb(static_cast<float>(phase), &r, &g, &b);

		glBegin(GL_TRIANGLE_FAN);
		glColor3f(1.0f, 1.0f, 1.0f);	// 中心は白、周りに向かって色を付ける
		glVertex2d(0.0, 0.0);
		glColor3f(r, g, b);
		for (int i = 0; i <= scene.vertex_count; i++)
		{
			const double theta = 2.0 * kPi * i / scene.vertex_count + kPi / 2.0;	// 1つ目の頂点を真上にする
			glVertex2d(radius * std::cos(theta), radius * std::sin(theta));
		}
		glEnd();
	}

	// スライダーの窓
	void DrawControls()
	{
		ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
		ImGui::Begin(u8"スライダー", nullptr, ImGuiWindowFlags_AlwaysAutoResize);

		// 縦スライダー。VSliderScalar は値をポインタで受け取るので、型（ImGuiDataType_S32 = int）を合わせる。
		// 最後の引数は v1.78 以降 ImGuiSliderFlags（以前は float power だった。1.0f を渡すと flags = 1 になり、
		// 互換のためだけに許されている）。Ctrl+クリックで数値を直接入れても範囲外にならないよう AlwaysClamp を付ける
		static const int min_vertex = kMinVertexCount;
		static const int max_vertex = kMaxVertexCount;
		ImGui::VSliderScalar(u8"##頂点", ImVec2(24, 160), ImGuiDataType_S32, &scene.vertex_count,
			&min_vertex, &max_vertex, u8"%d", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SetItemTooltip(u8"頂点の数");
		ImGui::SameLine();

		static const int min_size = kMinSizePercent;
		static const int max_size = kMaxSizePercent;
		ImGui::VSliderScalar(u8"##大きさ", ImVec2(24, 160), ImGuiDataType_S32, &scene.size_percent,
			&min_size, &max_size, u8"%d", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SetItemTooltip(u8"大きさ（%%）");
		ImGui::SameLine();

		ImGui::BeginGroup();
		ImGui::Text(u8"左: 頂点の数 %d", scene.vertex_count);
		ImGui::Text(u8"右: 大きさ %d%%", scene.size_percent);
		ImGui::Checkbox(u8"再生", &scene.playing);
		ImGui::EndGroup();

		// 横スライダー。つかんでいる間は再生を止め、手で動かしたコマを表示する
		ImGui::SetNextItemWidth(300);
		ImGui::SliderInt(u8"フレーム", &scene.current_frame_count, kMinFrameCount, kMaxFrameCount,
			u8"%d コマ目", ImGuiSliderFlags_AlwaysClamp);
		if (ImGui::IsItemActive())
		{
			scene.elapsed_ms = 0;
		}

		ImGui::End();
	}

	void Display()
	{
		ImGui_ImplOpenGL2_NewFrame();
		ImGui_ImplGLUT_NewFrame();
		ImGui::NewFrame();

		DrawControls();

		ImGui::Render();
		const ImGuiIO& io = ImGui::GetIO();
		DrawShape(static_cast<int>(io.DisplaySize.x), static_cast<int>(io.DisplaySize.y));
		ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());

		glutSwapBuffers();
	}

	// 一定間隔で描き直す（ImGui はマウスの位置などを毎フレーム描き直して反映する）。
	// 再生中は kFrameIntervalMs ごとに1コマ進める
	void Timer(int /*value*/)
	{
		const bool dragging = ImGui::IsAnyItemActive();
		if (scene.playing && !dragging)
		{
			scene.elapsed_ms += kRedrawIntervalMs;
			if (scene.elapsed_ms >= kFrameIntervalMs)
			{
				scene.elapsed_ms = 0;
				scene.current_frame_count++;
				if (scene.current_frame_count > kMaxFrameCount)
				{
					scene.current_frame_count = kMinFrameCount;
				}
			}
		}
		glutPostRedisplay();
		glutTimerFunc(kRedrawIntervalMs, Timer, 0);
	}

	// 既定のフォントには日本語が無いので、Windows の日本語フォントを読む（無ければ既定のフォントのまま）
	void LoadJapaneseFont(ImGuiIO& io)
	{
		const char* const candidates[] = {
			"C:\\Windows\\Fonts\\meiryo.ttc",
			"C:\\Windows\\Fonts\\YuGothM.ttc",
			"C:\\Windows\\Fonts\\msgothic.ttc",
		};
		for (const char* path : candidates)
		{
			if (::GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES)
			{
				io.Fonts->AddFontFromFileTTF(path, 18.0f, nullptr, io.Fonts->GetGlyphRangesJapanese());
				return;
			}
		}
	}
}

int main(int argc, char** argv)
{
	glutInit(&argc, argv);
	// ウィンドウを閉じても exit せず glutMainLoop から戻らせ、ImGui の後片付けをする
	glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
	glutInitWindowPosition(100, 50);
	glutInitWindowSize(800, 600);
	glutInitDisplayMode(GLUT_RGBA | GLUT_DOUBLE);
	glutCreateWindow("ImGui スライダー");

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.IniFilename = nullptr;	// 窓の位置を imgui.ini に保存しない（exe の横にファイルを作らない）
	ImGui::StyleColorsDark();
	LoadJapaneseFont(io);

	ImGui_ImplGLUT_Init();
	ImGui_ImplOpenGL2_Init();

	// マウス・キー・ウィンドウサイズの変更は ImGui のバックエンドが受け取る。描画は自前の Display
	ImGui_ImplGLUT_InstallFuncs();
	glutDisplayFunc(Display);
	glutTimerFunc(kRedrawIntervalMs, Timer, 0);

	glutMainLoop();

	ImGui_ImplOpenGL2_Shutdown();
	ImGui_ImplGLUT_Shutdown();
	ImGui::DestroyContext();
	return 0;
}
