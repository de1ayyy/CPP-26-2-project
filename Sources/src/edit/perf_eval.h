// 편집 성능과 자원 사용 측정 (제안서의 성능 목표와 비교).
// - 편집 버퍼: 큰 문서에 한 글자씩 여러 번 넣을 때 piece table과 단순 문자열
//   (std::u32string의 insert)의 시간을 비교하고, 두 결과가 같은지 확인함.
// - 편집기: 문서를 열어 첫 화면을 만들기까지, 키 하나를 처리하고 화면 출력을
//   만들기까지 걸리는 시간과 그때까지의 최대 메모리를 잼.

#ifndef TERDOC_EDIT_PERF_EVAL_H_
#define TERDOC_EDIT_PERF_EVAL_H_

#include <cstddef>
#include <iosfwd>
#include <string>
#include <vector>

#include "terminal/key.h"

namespace terdoc {

// texts를 줄바꿈으로 이어 붙이기를 되풀이해 UTF-8로 bytes 바이트 이상인 글을 만듦.
// texts가 비었거나 모두 빈 글이면 빈 글
std::u32string RepeatToSize(const std::vector<std::u32string>& texts,
                            std::size_t bytes);

// 편집 버퍼 비교 결과
struct BufferResult {
  double piece_ms = 0;   // piece table
  double string_ms = 0;  // std::u32string
  bool same = false;     // 두 방법의 결과 글이 같음
};

// text에 글자 ch를 count번 넣음. scattered면 넣을 자리를 seed로 정한 무작위
// 위치로, 아니면 가운데 한 곳에서 이어서 넣음(타자 치듯)
BufferResult MeasureBuffer(const std::u32string& text, char32_t ch, int count,
                           bool scattered, unsigned seed);

// 편집기 측정 결과 (시간은 밀리초)
struct EditorResult {
  double open_ms = 0;  // 파일 읽기, 편집기 준비, 첫 화면 출력 만들기
  double key_average_ms = 0;
  double key_max_ms = 0;
  double peak_mb = 0;  // 측정 뒤 이 프로세스의 최대 메모리 (모르면 0)
};

// text를 folder 안의 임시 문서로 저장해 열고, keys를 하나씩 누르며 잼.
// 키마다 Editor::HandleKey, Draw, Screen::Render를 모두 거침
EditorResult MeasureEditor(const std::u32string& text,
                           const std::vector<Key>& keys,
                           const std::string& folder,
                           const std::string& model_path);

// 이 프로세스가 지금까지 쓴 최대 메모리(MB). 모르면 0
double PeakMemoryMb();

// terdoc --perf-eval <보고서 폴더> [모델 파일]
// 보고서를 되풀이해 1MB와 10MB 문서를 만들어 위의 두 가지를 잼
int RunPerfEvalCommand(const std::vector<std::string>& args, std::ostream& out,
                       std::ostream& err);

}  // namespace terdoc

#endif  // TERDOC_EDIT_PERF_EVAL_H_
