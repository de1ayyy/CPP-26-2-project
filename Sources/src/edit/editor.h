// 문서 편집 화면.
// 키 입력을 한글 조합기와 텍스트 버퍼로 보내고, 화면에 보일 줄과 상태 표시줄을 만듦.
// 터미널 입출력과 분리해 두어 테스트에서 키를 넣고 결과를 확인할 수 있음.

#ifndef TERDOC_EDIT_EDITOR_H_
#define TERDOC_EDIT_EDITOR_H_

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ai/report_assistant.h"
#include "ai/type_guesser.h"
#include "edit/edit_command.h"
#include "edit/piece_table.h"
#include "file/input_journal.h"
#include "file/version_store.h"
#include "input/hangul_composer.h"
#include "terminal/key.h"
#include "terminal/terminal.h"

namespace terdoc {

class Editor {
 public:
  explicit Editor(std::string path);

  // 문서 파일을 읽음. 파일이 없으면 빈 새 문서로 시작함.
  // 터독터독 문서가 아니거나 읽을 수 없으면 error에 이유를 적고 false를 반환함.
  // 읽은 뒤 입력 기록 파일(문서 이름 + ".journal")을 만들어 바꾼 내용을 적음.
  // 강제 종료로 남은 입력 기록이 있으면 문서에 다시 적용해 복구함.
  bool Open(std::string& error);

  // 키 하나를 처리함. 프로그램을 끝내야 하면 false를 반환함.
  // 문서를 바꿨으면 입력 기록에 덧붙이고 디스크에 내림.
  // 끝낼 때는 입력 기록 파일을 지움.
  bool HandleKey(const Key& key);

  // 입력 기록 파일 경로
  std::string JournalPath() const { return path_ + ".journal"; }
  bool journaling() const { return journal_.is_open(); }

  struct View {
    std::vector<std::string> lines;  // 화면 줄. 마지막 줄은 상태 표시줄
    int cursor_row = 1;              // 1부터 세는 커서 위치
    int cursor_col = 1;
  };
  // 화면 크기에 맞춰 보여 줄 내용을 만듦. 긴 줄은 화면 폭에서 줄바꿈함.
  View Draw(ScreenSize size);

  // 화면에 보이는 문서 내용 (조합 중인 글자 포함, UTF-8)
  std::string Text() const;
  // 블록으로 선택한 글 (UTF-8). 선택하지 않았으면 빈 문자열
  std::string SelectedText() const;
  bool hangul_mode() const { return hangul_mode_; }
  // Ctrl+F로 연 찾기 입력 중이면 true (바꾸기 입력도 포함)
  bool searching() const { return searching_; }
  // Ctrl+R로 연 바꾸기 입력 중이면 true
  bool replacing() const { return replacing_; }
  // Ctrl+W로 연 명령 기록 입력 중이면 true
  bool recording() const { return recording_; }
  bool modified() const { return modified_; }
  const std::string& message() const { return message_; }

  // Ctrl+L로 찾을 지난 보고서 폴더. 정하지 않으면 문서가 있는 폴더를 씀
  void set_reports_folder(std::string folder);
  // Ctrl+L로 연 비슷한 기록 창이 열려 있으면 true
  bool similar_open() const { return similar_open_; }
  const std::vector<SimilarRecord>& similar() const { return similar_; }
  std::size_t similar_selected() const { return similar_selected_; }
  // Ctrl+N으로 연 조치 초안 창이 열려 있으면 true
  bool draft_open() const { return draft_open_; }
  const ActionDraft& draft() const { return draft_; }
  std::size_t draft_selected() const { return draft_selected_; }

  // 상태 표시줄에 장애 유형을 보여 줄 때 쓰는 모델 파일(--train으로 저장).
  // 정하지 않거나 파일이 없으면 유형을 보여 주지 않음
  void set_model_path(std::string path);
  // 지금 문서의 유형 글 (예: "유형 디스크 83%"). 모델이 없거나 문서가 비면 ""
  std::string TypeLabel();
  // text(지금 버퍼의 글)로 구함. 화면을 그릴 때 글을 다시 꺼내지 않도록 씀
  std::string TypeLabel(const std::u32string& text);

  // Ctrl+O로 연 버전 창이 열려 있으면 true. 목록은 새 버전부터
  bool versions_open() const { return versions_open_; }
  const std::vector<VersionInfo>& versions() const { return versions_; }
  std::size_t version_selected() const { return version_selected_; }
  // 버전 창의 검사 결과 (versions()와 같은 순서)
  const std::vector<VersionState>& version_states() const {
    return version_states_;
  }

  // Ctrl+T 장애 보고서 양식에 넣을 시각과 장비 이름을 정함 (테스트용).
  // Ctrl+S로 남기는 버전의 시각도 같이 씀.
  // 비워 두면 지금 시각과 이 컴퓨터 이름을 씀
  void set_report_source(std::string time, std::string host);

 private:
  // 키 하나에 맞는 일을 함. 끝내야 하면 false
  bool Dispatch(const Key& key);
  // 찾기 입력 중에 누른 키를 처리함
  void DispatchSearch(const Key& key);
  // 찾을 글(query_)을 커서 다음(forward) 또는 앞에서 찾아 블록으로 선택함
  void Find(bool forward);
  // 선택한 글이 찾을 글이면 바꿀 글로 바꾸고 다음을 찾음. 아니면 찾기만 함
  void ReplaceCurrent();
  // 문서에 있는 찾을 글을 모두 바꿈. 한 번의 되돌리기로 모두 되돌림
  void ReplaceAll();
  // 찾기·바꾸기 입력을 상태 표시줄 안내로 만듦
  std::string SearchPrompt() const;
  // 명령 기록 입력 중에 누른 키를 처리함
  void DispatchRecord(const Key& key);
  // 입력한 명령을 실행하거나 로그 구간을 읽어 커서 자리에 기록으로 넣음
  void InsertRecord();
  // 커서가 있는 문단과 비슷한 지난 기록을 찾아 아래 창에 보여 줌
  void OpenSimilar();
  // 비슷한 기록 창이 열려 있을 때 누른 키를 처리함. 창에서 쓰지 않는 키면
  // 창을 닫고 false를 반환해 평소처럼 처리하게 함
  bool DispatchSimilar(const Key& key);
  // 고른 기록을 커서가 있는 문단 아래에 출처와 함께 인용해 넣음
  void InsertSimilar();
  void CloseSimilar();
  // 비슷한 기록 창의 화면 줄들 (화면 폭 cols, 최대 max_rows줄)
  std::vector<std::string> SimilarPane(int cols, int max_rows) const;
  // 문서의 증상·로그 요약·유형으로 지난 보고서의 조치 문장을 골라 아래 창에
  // 보여 줌
  void OpenDraft();
  // 조치 초안 창이 열려 있을 때 누른 키를 처리함. 창에서 쓰지 않는 키면 창을
  // 닫고 false를 반환해 평소처럼 처리하게 함
  bool DispatchDraft(const Key& key);
  // 고른 문장을 출처와 함께 커서가 있는 줄 다음 줄에 넣음. 한 번에 되돌림
  void InsertDraft();
  void CloseDraft();
  // 조치 초안 창의 화면 줄들 (화면 폭 cols, 최대 max_rows줄)
  std::vector<std::string> DraftPane(int cols, int max_rows) const;
  std::string DraftMessage() const;
  // 남긴 버전 목록을 아래 창에 보여 줌 (새 버전부터)
  void OpenVersions();
  // 버전 창이 열려 있을 때 누른 키를 처리함. 창에서 쓰지 않는 키면 창을
  // 닫고 false를 반환해 평소처럼 처리하게 함
  bool DispatchVersions(const Key& key);
  // 고른 버전으로 문서 전체를 바꿈. 한 번의 되돌리기로 돌아옴
  void RestoreVersion();
  void CloseVersions();
  // 버전 창의 화면 줄들 (화면 폭 cols, 최대 max_rows줄)
  std::vector<std::string> VersionPane(int cols, int max_rows) const;
  // 모델 파일을 처음 한 번 읽어 분류기를 돌려줌. 모델이 없으면 nullptr
  TypeGuesser* Guesser();
  // 장애 보고서 양식을 넣음. 이미 양식이 있으면 유형 칸만 다시 채움
  void InsertReportForm();
  // 선택한 글에 서식(굵게 **, 밑줄 __)을 켜거나 끔. 한 번에 되돌림
  void ToggleStyle(const std::u32string& mark);
  // 커서가 있는 문단의 정렬을 왼쪽 → 가운데 → 오른쪽 순서로 바꿈
  void CycleAlign();
  // 커서 자리에 쪽 나눔 줄을 넣음
  void InsertPageBreak();
  void StartJournal();
  // 버퍼에 모인 변경을 입력 기록에 덧붙임
  void FlushJournal();
  void Insert(const std::u32string& text);
  // [position, position + count)를 지움. 지우기 전 커서 위치를 함께 기록함
  void Erase(std::size_t position, std::size_t count);
  void UndoOrRedo(bool redo);
  void CommitComposing();
  void Save();
  void MoveVertically(int lines);
  // 선택한 범위 [begin, end). 선택하지 않았거나 비어 있으면 false
  bool Selection(std::size_t& begin, std::size_t& end) const;
  // 선택한 글을 지움. 지운 글이 있으면 true
  bool EraseSelection();
  void ClearSelection();
  void Copy(bool cut);
  void Paste();
  // type: 오른쪽에 함께 보여 줄 장애 유형 글, text: 지금 버퍼의 글
  std::string StatusBar(int cols, const std::string& type,
                        const std::u32string& text) const;

  std::string path_;
  PieceTable buffer_;
  UndoHistory history_;  // 문서를 바꾸는 일은 모두 이 기록을 거침
  JournalWriter journal_;  // 강제 종료 후 복구를 위한 입력 기록
  HangulComposer composer_;
  std::size_t cursor_ = 0;   // 버퍼 안의 글자 위치
  std::size_t top_row_ = 0;  // 화면 맨 위에 보이는 줄 (줄바꿈한 화면 줄 기준)
  int goal_column_ = -1;     // 위아래로 움직일 때 머무를 화면 칸 (-1은 없음)
  // 블록 선택을 시작한 위치. 선택 범위는 anchor_와 cursor_ 사이
  std::optional<std::size_t> anchor_;
  bool block_mode_ = false;  // Ctrl+B로 켬. Shift 없이 움직여도 선택을 넓힘
  std::u32string clipboard_;  // 복사하거나 잘라낸 글 (프로그램 안에서만 씀)
  bool searching_ = false;
  std::u32string query_;  // 찾을 글. 다음에 Ctrl+F를 누르면 그대로 보여 줌
  bool replacing_ = false;
  std::u32string replacement_;  // 바꿀 글
  bool editing_replacement_ = false;  // true면 입력한 글이 바꿀 글에 들어감
  // 찾을 글과 바꿀 글을 입력할 때 쓰는 한글 조합기
  HangulComposer query_composer_;
  bool recording_ = false;
  std::string record_input_;  // Ctrl+W로 입력하는 명령 (UTF-8)
  std::string reports_folder_;
  std::unique_ptr<ReportAssistant> assistant_;  // 처음 Ctrl+L을 누를 때 만듦
  bool similar_open_ = false;
  std::vector<SimilarRecord> similar_;
  std::size_t similar_selected_ = 0;
  bool draft_open_ = false;
  ActionDraft draft_;
  std::size_t draft_selected_ = 0;
  VersionStore version_store_;  // 저장할 때마다 버전을 남김
  bool versions_open_ = false;
  std::vector<VersionInfo> versions_;  // 버전 창의 목록 (새 버전부터)
  std::size_t version_selected_ = 0;
  std::vector<VersionState> version_states_;  // 창을 열 때 해시 체인 검사
  std::string model_path_;
  bool model_tried_ = false;  // 모델 파일은 처음 한 번만 읽음
  std::unique_ptr<TypeGuesser> guesser_;  // 모델을 읽었을 때만 있음
  // 마지막으로 분류한 문서의 해시. 같으면 다시 분류하지 않음. 문서를 통째로
  // 들고 있지 않아 큰 문서에서 메모리를 덜 씀
  std::size_t classified_hash_ = 0;
  bool classified_ = false;
  std::string type_label_;
  std::string report_time_;  // 비면 지금 시각
  std::string report_host_;  // 비면 이 컴퓨터 이름
  bool hangul_mode_ = true;  // true면 영문 키를 두벌식 한글로 조합함
  bool modified_ = false;
  bool quit_pending_ = false;  // 저장하지 않고 끝내려 할 때 한 번 더 묻기 위함
  std::string message_;        // 상태 표시줄에 보여 줄 안내
};

}  // namespace terdoc

#endif  // TERDOC_EDIT_EDITOR_H_
