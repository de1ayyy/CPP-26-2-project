#include "edit/editor.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <memory>
#include <system_error>
#include <utility>

#include "ai/log_summary.h"
#include "edit/cursor_motion.h"
#include "edit/journal_replay.h"
#include "edit/report_template.h"
#include "edit/text_format.h"
#include "edit/text_search.h"
#include "file/command_record.h"
#include "file/document_file.h"
#include "text/utf8.h"

namespace terdoc {
namespace {

constexpr char kHelp[] =
    "Ctrl+S 저장 | Ctrl+T 보고서 양식 | Ctrl+F 찾기 | Ctrl+R 바꾸기 | "
    "Ctrl+L 비슷한 기록 | Ctrl+N 조치 초안 | Ctrl+E 굵게 | Ctrl+U 밑줄 | "
    "Ctrl+D 정렬 | "
    "Ctrl+P 쪽 나눔 | Ctrl+O 버전 | Ctrl+W 명령 기록 | Ctrl+K 한/영 | "
    "Ctrl+Z 되돌리기 | Ctrl+Q 끝내기";
constexpr char kSearchHelp[] = "Enter 다음 | ↑ 이전 | Esc 끝";
constexpr char kReplaceHelp[] =
    "Tab 칸 바꿈 | Enter 바꾸고 다음 | Ctrl+A 모두 | Esc 끝";
constexpr char kSimilarHelp[] = "↑↓ 고르기 | Enter 인용 넣기 | Esc 닫기";
constexpr char kDraftHelp[] = "↑↓ 고르기 | Enter 출처와 함께 넣기 | Esc 닫기";
constexpr char kVersionHelp[] = "↑↓ 고르기 | Enter 이 버전으로 | Esc 닫기";
constexpr char kRecordHelp[] =
    "Enter 실행해 넣기 | @파일 시작-끝 로그 구간 | #파일 [시작-끝] 로그 요약 | "
    "Esc 취소";
constexpr int kPageLines = 10;  // Page Up/Down으로 움직이는 줄 수
constexpr std::size_t kSimilarCount = 3;  // Ctrl+L로 보여 줄 기록 수
constexpr int kVersionRows = 5;  // Ctrl+O 버전 창에 한 번에 보여 줄 버전 수

bool IsMovement(KeyType type) {
  switch (type) {
    case KeyType::kUp:
    case KeyType::kDown:
    case KeyType::kLeft:
    case KeyType::kRight:
    case KeyType::kHome:
    case KeyType::kEnd:
    case KeyType::kPageUp:
    case KeyType::kPageDown:
      return true;
    default:
      return false;
  }
}

std::string ToUtf8(const std::u32string& text) {
  std::string out;
  for (CodePoint ch : text) AppendUtf8(ch, out);
  return out;
}

// 글자 밝기: 0 보통, 1 굵게, 2 흐리게(서식 표시). 표시 글자는 흐리게가 우선함
int Intensity(std::uint8_t style) {
  if ((style & kStyleMark) != 0) return 2;
  return (style & kStyleBold) != 0 ? 1 : 0;
}

// 글자 서식을 from에서 to로 바꾸는 SGR 시퀀스. 같으면 빈 문자열.
// 굵게(1)와 흐리게(2)는 함께 22로 끄므로, 밝기가 바뀌면 끄고 다시 켬
std::string StyleChange(std::uint8_t from, std::uint8_t to) {
  std::string out;
  const int was = Intensity(from);
  const int now = Intensity(to);
  if (was != now) {
    if (was != 0) out += "\x1b[22m";
    if (now == 1) out += "\x1b[1m";
    if (now == 2) out += "\x1b[2m";
  }
  const bool had_underline = (from & kStyleUnderline) != 0;
  const bool has_underline = (to & kStyleUnderline) != 0;
  if (had_underline != has_underline) {
    out += has_underline ? "\x1b[4m" : "\x1b[24m";
  }
  return out;
}

// 줄바꿈한 화면 줄 하나: 표시할 글자의 [begin, end) 범위
struct Row {
  std::size_t begin;
  std::size_t end;
};

// 글을 화면 폭(cols)에 맞춰 화면 줄로 나눔. 한글처럼 2칸인 글자도 폭으로 계산함.
std::vector<Row> WrapRows(const std::u32string& text, int cols) {
  std::vector<Row> rows;
  std::size_t begin = 0;
  int width = 0;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] == U'\n') {
      rows.push_back({begin, i});
      begin = i + 1;
      width = 0;
      continue;
    }
    const int char_width = DisplayWidth(text[i]);
    if (width + char_width > cols) {
      rows.push_back({begin, i});
      begin = i;
      width = 0;
    }
    width += char_width;
  }
  rows.push_back({begin, text.size()});
  return rows;
}

int WidthOf(const std::u32string& text, std::size_t begin, std::size_t end) {
  int width = 0;
  for (std::size_t i = begin; i < end; ++i) width += DisplayWidth(text[i]);
  return width;
}

// 화면 줄 하나가 쪽 나눔 줄 전체이면 true (좁은 화면에서 나뉘면 false)
bool IsBreakRow(const std::u32string& text, const Row& row) {
  const bool line_start = row.begin == 0 || text[row.begin - 1] == U'\n';
  const bool line_end = row.end == text.size() || text[row.end] == U'\n';
  return line_start && line_end && IsPageBreak(text, row.begin, row.end);
}

// 화면 줄마다 앞에 넣을 빈칸 수. 가운데 정렬한 문단은 남는 칸의 절반,
// 오른쪽 정렬한 문단은 남는 칸 전부. 줄바꿈한 화면 줄마다 따로 맞춤
std::vector<int> AlignPads(const std::u32string& text,
                           const std::vector<Row>& rows, int cols) {
  std::vector<int> pads(rows.size(), 0);
  Align align = Align::kLeft;
  for (std::size_t r = 0; r < rows.size(); ++r) {
    const std::size_t begin = rows[r].begin;
    if (r == 0 || text[begin - 1] == U'\n') {  // 새 문단의 첫 화면 줄
      std::size_t end = text.find(U'\n', begin);
      if (end == std::u32string::npos) end = text.size();
      align = AlignOf(text, begin, end).align;
    }
    const int room =
        std::max(0, cols - WidthOf(text, rows[r].begin, rows[r].end));
    if (align == Align::kCenter) pads[r] = room / 2;
    if (align == Align::kRight) pads[r] = room;
  }
  return pads;
}

// UTF-8 문자열을 화면 폭 width 안에 들어가도록 자름
std::string FitWidth(const std::string& text, int width) {
  std::string out;
  int used = 0;
  for (CodePoint ch : DecodeUtf8(text)) {
    const int char_width = DisplayWidth(ch);
    if (used + char_width > width) break;
    AppendUtf8(ch, out);
    used += char_width;
  }
  return out;
}

std::string FileName(const std::string& path) {
  const std::size_t slash = path.find_last_of("/\\");
  return slash == std::string::npos ? path : path.substr(slash + 1);
}

// 문서가 있는 폴더. 경로에 폴더가 없으면 지금 폴더(".")
std::string FolderOf(const std::string& path) {
  const std::size_t slash = path.find_last_of("/\\");
  if (slash == std::string::npos) return ".";
  return slash == 0 ? path.substr(0, 1) : path.substr(0, slash);
}

bool IsBlankLine(const std::u32string& text, std::size_t begin,
                 std::size_t end) {
  for (std::size_t i = begin; i < end; ++i) {
    if (text[i] != U' ' && text[i] != U'\t' && text[i] != U'\r') return false;
  }
  return true;
}

// 커서가 있는 문단(빈 줄로 나뉜 줄들)의 범위 [begin, end).
// 커서가 빈 줄에 있으면 begin == end
void ParagraphAt(const std::u32string& text, std::size_t position,
                 std::size_t& begin, std::size_t& end) {
  begin = LineStart(text, position);
  end = LineEnd(text, position);
  if (IsBlankLine(text, begin, end)) {
    end = begin;
    return;
  }
  while (begin > 0) {
    const std::size_t previous = LineStart(text, begin - 1);
    if (IsBlankLine(text, previous, begin - 1)) break;
    begin = previous;
  }
  while (end < text.size()) {
    const std::size_t next = LineEnd(text, end + 1);
    if (IsBlankLine(text, end + 1, next)) break;
    end = next;
  }
}

// 여러 줄 글을 한 줄로 보여 줌 (줄바꿈은 " / ")
std::string OneLine(const std::string& text) {
  std::string out;
  for (char ch : text) {
    if (ch == '\r') continue;
    out += ch == '\n' ? std::string(" / ") : std::string(1, ch);
  }
  return out;
}

std::string Score(double score) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%.2f", score);
  return buffer;
}

}  // namespace

Editor::Editor(std::string path)
    : path_(std::move(path)),
      reports_folder_(FolderOf(path_)),
      version_store_(path_),
      message_(kHelp) {}

void Editor::set_model_path(std::string path) {
  model_path_ = std::move(path);
  model_tried_ = false;
  guesser_.reset();
  classified_ = false;
  type_label_.clear();
}

TypeGuesser* Editor::Guesser() {
  if (model_path_.empty()) return nullptr;
  if (!model_tried_) {
    model_tried_ = true;
    guesser_ = std::make_unique<TypeGuesser>();
    std::string error;
    if (!guesser_->Load(model_path_, error)) {
      guesser_.reset();
      // 모델이 없는 것은 흔하므로 알리지 않고, 깨진 파일만 알림
      std::error_code ignored;
      if (std::filesystem::exists(std::filesystem::u8path(model_path_),
                                  ignored)) {
        message_ = error;
      }
    }
  }
  return guesser_.get();
}

std::string Editor::TypeLabel() { return TypeLabel(buffer_.Text()); }

std::string Editor::TypeLabel(const std::u32string& text) {
  TypeGuesser* guesser = Guesser();
  if (!guesser) return "";
  if (text.find_first_not_of(U" \t\r\n") == std::u32string::npos) return "";
  const std::size_t hash = std::hash<std::u32string>()(text);
  if (!classified_ || hash != classified_hash_) {
    classified_ = true;
    classified_hash_ = hash;
    type_label_ = DescribeType(guesser->Guess(text));
  }
  return type_label_;
}

void Editor::set_report_source(std::string time, std::string host) {
  report_time_ = std::move(time);
  report_host_ = std::move(host);
}

void Editor::InsertReportForm() {
  CommitComposing();
  ClearSelection();
  const std::u32string text = buffer_.Text();
  const std::string utf8 = ToUtf8(text);
  const bool blank = utf8.find_first_not_of(" \t\r\n") == std::string::npos;
  std::string type;
  if (TypeGuesser* guesser = Guesser(); guesser && !blank) {
    type = ReportTypeValue(guesser->Guess(utf8));
  }
  const std::vector<CodePoint> type_chars = DecodeUtf8(type);
  const std::u32string type_text(type_chars.begin(), type_chars.end());

  std::size_t begin = 0;
  std::size_t end = 0;
  if (FindHeaderField(text, U"유형", begin, end)) {
    // 이미 양식이 있음: 지금 문서로 다시 분류해 유형 칸만 바꿈
    if (type.empty()) {
      message_ = "유형을 정할 모델이 없음 (" +
                 (model_path_.empty() ? std::string("model.bin")
                                      : model_path_) +
                 ", --train으로 만듦)";
      return;
    }
    // 바꾸기 명령 하나로 바꿔 한 번의 되돌리기로 되돌림
    history_.Seal();
    cursor_ = history_.Execute(
        std::make_unique<ReplaceCommand>(std::vector<std::size_t>{begin},
                                         text.substr(begin, end - begin),
                                         type_text),
        buffer_);
    history_.Seal();
    modified_ = true;
    message_ = "유형 칸을 채움: " + type + " | Ctrl+Z 되돌리기";
    return;
  }

  ReportFields fields;
  fields.time = report_time_.empty() ? CurrentReportTime() : report_time_;
  fields.host = report_host_.empty() ? HostName() : report_host_;
  fields.type = type;
  // 빈 문서에는 전체 양식, 글이 있으면 맨 위에 머리만 넣고 글은 아래에 둠
  const std::vector<CodePoint> chars =
      DecodeUtf8(blank ? ReportTemplate(fields) : ReportHeader(fields));
  const std::u32string form(chars.begin(), chars.end());
  history_.Seal();
  if (blank && !text.empty()) {  // 공백뿐인 문서는 양식으로 바꿈
    history_.Execute(std::make_unique<ReplaceCommand>(
                         std::vector<std::size_t>{0}, text, form),
                     buffer_);
    modified_ = true;
  } else {
    cursor_ = 0;
    Insert(form);
  }
  history_.Seal();
  cursor_ = 4;  // "제목: " 뒤에서 바로 입력함
  message_ = "보고서 양식을 넣음 | 제목부터 입력함 | Ctrl+Z 되돌리기";
}

void Editor::set_reports_folder(std::string folder) {
  reports_folder_ = std::move(folder);
  assistant_.reset();  // 다음 Ctrl+L에서 새 폴더로 다시 색인함
}

bool Editor::Open(std::string& error) {
  std::u32string text;
  switch (LoadDocument(path_, text)) {
    case LoadResult::kOk:
      buffer_ = PieceTable(std::move(text));
      StartJournal();
      return true;
    case LoadResult::kNotFound:
      message_ = std::string("새 문서 | ") + kHelp;
      StartJournal();
      return true;
    case LoadResult::kNotDocument:
      error = "터독터독 문서(.tdoc)가 아님: " + path_;
      return false;
    case LoadResult::kReadError:
      break;
  }
  error = "파일을 읽을 수 없음: " + path_;
  return false;
}

void Editor::StartJournal() {
  std::vector<JournalRecord> left;
  const JournalReadResult found = ReadJournal(JournalPath(), left);
  if (found == JournalReadResult::kNotJournal ||
      found == JournalReadResult::kReadError) {
    // 터독터독 기록이 아닌 파일은 지우지 않고 그대로 둠
    message_ = "입력 기록 파일을 읽을 수 없어 이번에는 기록하지 않음: " +
               FileName(JournalPath());
    return;
  }
  std::string error;
  if (left.empty() && found != JournalReadResult::kDamagedTail) {
    if (!journal_.Start(JournalPath(), error)) {
      message_ = "입력 기록 없이 편집함. " + error;
      return;
    }
    buffer_.set_record_changes(true);
    return;
  }

  // 지난번에 끝내지 못하고 남은 기록: 문서에 다시 적용해 복구함
  const ReplayResult replay = ReplayJournal(left, buffer_);
  if (replay.applied < left.size()) {
    // 문서와 맞지 않는 기록이 있음. 잘라 내기 전에 원래 기록을 남겨 둠
    std::error_code ignored;
    std::filesystem::copy_file(
        std::filesystem::u8path(JournalPath()),
        std::filesystem::u8path(JournalPath() + ".bak"),
        std::filesystem::copy_options::overwrite_existing, ignored);
  }
  if (replay.applied > 0) {
    modified_ = true;
    cursor_ = std::min(replay.cursor, buffer_.Length());
  }
  message_ = "강제 종료 전 입력 " + std::to_string(replay.applied) +
             "개를 복구함. Ctrl+S로 저장함";
  if (replay.applied < left.size()) {
    message_ += " | 문서와 맞지 않는 기록은 .bak에 남김";
  } else if (found == JournalReadResult::kDamagedTail) {
    message_ += " | 끝부분의 깨진 기록은 버림";
  }
  // 복구한 기록까지만 남기고 그 뒤에 이어 씀. 저장 전에 다시 꺼져도 복구됨
  if (!journal_.Resume(JournalPath(), replay.applied, error)) {
    message_ += " | 입력 기록 없이 편집함. " + error;
    return;
  }
  buffer_.set_record_changes(true);
}

void Editor::FlushJournal() {
  if (!journal_.is_open()) return;
  std::vector<JournalRecord> records;
  for (const BufferChange& change : buffer_.TakeChanges()) {
    if (change.insert) {
      const std::vector<JournalRecord> inserted =
          InsertRecords(change.position, change.text, 0);
      records.insert(records.end(), inserted.begin(), inserted.end());
    } else {
      JournalRecord erased;
      erased.op = JournalOp::kErase;
      erased.position = change.position;
      erased.value = static_cast<std::uint32_t>(change.count);
      records.push_back(erased);
    }
  }
  std::string error;
  if (!journal_.Append(std::move(records), error)) {
    message_ = "입력 기록 실패. " + error;
  }
}

bool Editor::HandleKey(const Key& key) {
  const bool keep_running = Dispatch(key);
  FlushJournal();
  if (!keep_running) journal_.Discard();  // 정상 종료라 복구할 일이 없음
  return keep_running;
}

bool Editor::Dispatch(const Key& key) {
  const bool asked_to_quit = quit_pending_;
  quit_pending_ = false;
  message_.clear();
  if (searching_) {
    DispatchSearch(key);
    return true;
  }
  if (recording_) {
    DispatchRecord(key);
    return true;
  }
  if (similar_open_ && DispatchSimilar(key)) return true;
  if (draft_open_ && DispatchDraft(key)) return true;
  if (versions_open_ && DispatchVersions(key)) return true;
  // 위아래로 이어서 움직일 때만 처음 칸을 기억함
  const bool vertical = key.type == KeyType::kUp ||
                        key.type == KeyType::kDown ||
                        key.type == KeyType::kPageUp ||
                        key.type == KeyType::kPageDown;
  if (!vertical) goal_column_ = -1;

  // 움직이는 키: Shift를 누르거나 블록 모드면 선택을 넓히고, 아니면 선택을 풂
  if (IsMovement(key.type)) {
    CommitComposing();
    history_.Seal();  // 다른 곳에서 입력한 글은 따로 되돌림
    if (key.shift || block_mode_) {
      if (!anchor_) anchor_ = cursor_;
    } else {
      anchor_.reset();
    }
  }

  switch (key.type) {
    case KeyType::kChar: {
      EraseSelection();  // 선택한 글은 새로 입력한 글로 바뀜
      const CodePoint jamo = hangul_mode_ ? DubeolsikJamo(key.ch) : 0;
      if (jamo != 0) {
        std::vector<CodePoint> done;
        composer_.Input(jamo, done);
        Insert(std::u32string(done.begin(), done.end()));
        modified_ = true;
      } else {
        CommitComposing();  // 숫자, 기호, 운영체제 입력기로 들어온 한글
        Insert(std::u32string(1, key.ch));
      }
      break;
    }
    case KeyType::kCtrl:
      CommitComposing();
      if (key.ch == 'Q') {
        if (modified_ && !asked_to_quit) {
          quit_pending_ = true;
          message_ = "저장하지 않은 내용이 있음. 끝내려면 Ctrl+Q를 한 번 더 누름";
          return true;
        }
        return false;
      }
      if (key.ch == 'S') Save();
      if (key.ch == 'F' || key.ch == 'R') {
        // 찾기(바꾸기) 입력 열기. 지난번에 입력한 글을 보여 줌
        searching_ = true;
        replacing_ = key.ch == 'R';
        // 찾을 글이 이미 있으면 바꿀 글부터 입력함
        editing_replacement_ = replacing_ && !query_.empty();
        message_ = SearchPrompt();
      }
      if (key.ch == 'G') Find(true);  // 지난번에 찾은 글을 다음에서 찾음
      if (key.ch == 'L') OpenSimilar();
      if (key.ch == 'N') OpenDraft();
      if (key.ch == 'O') OpenVersions();
      if (key.ch == 'W') {
        recording_ = true;
        record_input_.clear();
        message_ = std::string("명령 기록: | ") + kRecordHelp;
      }
      if (key.ch == 'T') InsertReportForm();
      if (key.ch == 'E') ToggleStyle(kBoldMark);
      if (key.ch == 'U') ToggleStyle(kUnderlineMark);
      if (key.ch == 'D') CycleAlign();
      if (key.ch == 'P') InsertPageBreak();
      if (key.ch == 'K') hangul_mode_ = !hangul_mode_;
      if (key.ch == 'C' || key.ch == 'X') Copy(key.ch == 'X');
      if (key.ch == 'V') Paste();
      if (key.ch == 'Z' || key.ch == 'Y') UndoOrRedo(key.ch == 'Y');
      if (key.ch == 'A') {  // 문서 전체 선택
        block_mode_ = false;
        anchor_ = 0;
        cursor_ = buffer_.Length();
      }
      if (key.ch == 'B') {  // 블록 모드 켜기·끄기
        block_mode_ = !block_mode_;
        if (block_mode_) {
          anchor_ = cursor_;
        } else {
          anchor_.reset();
        }
      }
      break;
    case KeyType::kEnter:
      CommitComposing();
      EraseSelection();
      Insert(U"\n");
      break;
    case KeyType::kTab:
      CommitComposing();
      EraseSelection();
      Insert(U"    ");
      break;
    case KeyType::kBackspace:
      if (EraseSelection()) break;
      if (composer_.Backspace()) {
        modified_ = true;  // 조합 중인 글자에서 자모 하나만 지움
      } else if (cursor_ > 0) {
        Erase(cursor_ - 1, 1);
      }
      break;
    case KeyType::kDelete:
      CommitComposing();
      if (EraseSelection()) break;
      if (cursor_ < buffer_.Length()) Erase(cursor_, 1);
      break;
    case KeyType::kLeft:
      CommitComposing();
      if (key.ctrl) {
        cursor_ = PreviousWord(buffer_.Text(), cursor_);
      } else if (cursor_ > 0) {
        --cursor_;
      }
      break;
    case KeyType::kRight:
      CommitComposing();
      if (key.ctrl) {
        cursor_ = NextWord(buffer_.Text(), cursor_);
      } else if (cursor_ < buffer_.Length()) {
        ++cursor_;
      }
      break;
    case KeyType::kUp:
      CommitComposing();
      MoveVertically(-1);
      break;
    case KeyType::kDown:
      CommitComposing();
      MoveVertically(1);
      break;
    case KeyType::kPageUp:
      CommitComposing();
      MoveVertically(-kPageLines);
      break;
    case KeyType::kPageDown:
      CommitComposing();
      MoveVertically(kPageLines);
      break;
    case KeyType::kHome:  // Ctrl+Home은 문서 처음
      CommitComposing();
      cursor_ = key.ctrl ? 0 : LineStart(buffer_.Text(), cursor_);
      break;
    case KeyType::kEnd:  // Ctrl+End는 문서 끝
      CommitComposing();
      cursor_ = key.ctrl ? buffer_.Length() : LineEnd(buffer_.Text(), cursor_);
      break;
    case KeyType::kEscape:
      CommitComposing();
      ClearSelection();
      break;
    case KeyType::kUnknown:
      CommitComposing();
      break;
  }

  std::size_t begin = 0;
  std::size_t end = 0;
  if (message_.empty() && Selection(begin, end)) {
    message_ = "블록 " + std::to_string(end - begin) +
               "자 | Ctrl+C 복사 | Ctrl+X 잘라내기";
  } else if (message_.empty() && block_mode_) {
    message_ = "블록 모드: 방향키로 선택함 | Esc 취소";
  }
  return true;
}

void Editor::DispatchRecord(const Key& key) {
  // 명령은 영문이 많으므로 두벌식으로 조합하지 않고 누른 글자 그대로 받음
  switch (key.type) {
    case KeyType::kChar:
      AppendUtf8(key.ch, record_input_);
      break;
    case KeyType::kBackspace: {
      std::vector<CodePoint> chars = DecodeUtf8(record_input_);
      if (!chars.empty()) chars.pop_back();
      record_input_ = EncodeUtf8(chars);
      break;
    }
    case KeyType::kEnter:
      InsertRecord();
      return;
    case KeyType::kEscape:
      recording_ = false;
      message_ = "명령 기록 취소";
      return;
    case KeyType::kCtrl:
      if (key.ch == 'W') {
        recording_ = false;
        message_ = "명령 기록 취소";
        return;
      }
      break;
    default:
      break;  // 입력 중에는 다른 키로 문서를 바꾸지 않음
  }
  message_ = "명령 기록: " + record_input_ + " | " + kRecordHelp;
}

void Editor::InsertRecord() {
  const std::string time =
      report_time_.empty() ? CurrentReportTime() : report_time_;
  std::string record;
  std::string error;
  const std::size_t start = record_input_.find_first_not_of(" \t");
  const bool summary =
      start != std::string::npos && record_input_[start] == '#';
  const bool made = summary
                        ? MakeSummaryRecord(record_input_, time, record, error)
                        : MakeRecord(record_input_, time, record, error);
  if (!made) {
    // 입력은 그대로 두어 고쳐서 다시 실행할 수 있게 함
    message_ = "명령 기록: " + record_input_ + " | " + error;
    return;
  }
  recording_ = false;
  ClearSelection();
  const std::u32string& text = buffer_.Text();
  // 기록은 줄 처음부터 넣음
  if (cursor_ > 0 && text[cursor_ - 1] != U'\n') record = "\n" + record;
  const std::vector<CodePoint> chars = DecodeUtf8(record);
  history_.Seal();
  Insert(std::u32string(chars.begin(), chars.end()));
  history_.Seal();
  const std::size_t lines =
      static_cast<std::size_t>(std::count(record.begin(), record.end(), '\n'));
  message_ = std::string(summary ? "로그 요약을 넣음 (" : "기록을 넣음 (") +
             std::to_string(lines) +
             "줄) | Ctrl+Z 되돌리기 | --verify로 변조 검사";
}

void Editor::DispatchSearch(const Key& key) {
  goal_column_ = -1;
  std::u32string& field = editing_replacement_ ? replacement_ : query_;
  std::vector<CodePoint> done;
  const bool is_char = key.type == KeyType::kChar;
  const CodePoint jamo = is_char && hangul_mode_ ? DubeolsikJamo(key.ch) : 0;
  if (jamo == 0 && key.type != KeyType::kBackspace) {
    query_composer_.Commit(done);  // 조합 중이던 글자를 입력 칸에 넣음
  }
  if (jamo != 0) query_composer_.Input(jamo, done);
  field.append(done.begin(), done.end());

  switch (key.type) {
    case KeyType::kChar:
      if (jamo == 0) field.push_back(key.ch);
      break;
    case KeyType::kBackspace:
      if (!query_composer_.Backspace() && !field.empty()) field.pop_back();
      break;
    case KeyType::kTab:  // 바꾸기에서 찾을 글과 바꿀 글 칸을 오감
      if (replacing_) editing_replacement_ = !editing_replacement_;
      break;
    case KeyType::kEnter:
      if (replacing_) {
        ReplaceCurrent();
      } else {
        Find(true);
      }
      break;
    case KeyType::kDown:
      Find(true);
      break;
    case KeyType::kUp:
      Find(false);
      break;
    case KeyType::kEscape:
      searching_ = false;  // 찾은 글은 블록으로 선택한 채 둠
      break;
    case KeyType::kCtrl:
      if (key.ch == 'F' || key.ch == 'R') searching_ = false;
      if (key.ch == 'G') Find(true);
      if (key.ch == 'A' && replacing_) ReplaceAll();
      if (key.ch == 'K') hangul_mode_ = !hangul_mode_;
      break;
    default:
      break;  // 찾기 입력 중에는 다른 키로 문서를 바꾸지 않음
  }

  if (!searching_) {
    replacing_ = false;
    editing_replacement_ = false;
    if (message_.empty()) message_ = "찾기 끝";
    return;
  }
  message_ = SearchPrompt();
}

std::string Editor::SearchPrompt() const {
  // 입력 중인 칸에는 조합 중인 글자를 붙여 보여 줌
  std::string query = ToUtf8(query_);
  std::string replacement = ToUtf8(replacement_);
  const CodePoint composing = query_composer_.Composing();
  if (composing != 0) {
    AppendUtf8(composing, editing_replacement_ ? replacement : query);
  }
  const std::string help = replacing_ ? kReplaceHelp : kSearchHelp;
  const std::string result = message_.empty() ? help : message_;
  if (!replacing_) return "찾기: " + query + " | " + result;
  // 입력 중인 칸을 [ ]로 표시함
  if (editing_replacement_) {
    replacement = "[" + replacement + "]";
  } else {
    query = "[" + query + "]";
  }
  return "찾기: " + query + " → 바꿀 글: " + replacement + " | " + result;
}

void Editor::ReplaceCurrent() {
  if (query_.empty()) {
    message_ = "찾을 글이 없음. Tab으로 찾을 글 칸에 입력함";
    return;
  }
  std::size_t begin = 0;
  std::size_t end = 0;
  const bool selected = Selection(begin, end);
  if (!selected || buffer_.Text().compare(begin, end - begin, query_) != 0) {
    Find(true);  // 먼저 찾아서 선택해 두고, 한 번 더 누르면 바꿈
    return;
  }
  history_.Seal();
  ClearSelection();
  cursor_ = history_.Execute(
      std::make_unique<ReplaceCommand>(std::vector<std::size_t>{begin},
                                       query_, replacement_),
      buffer_);
  history_.Seal();
  modified_ = true;
  Find(true);
  message_ = message_ == "찾지 못함" ? "바꿈 | 더 없음" : "바꿈 | " + message_;
}

void Editor::ToggleStyle(const std::u32string& mark) {
  const char* name = mark == kBoldMark ? "굵게" : "밑줄";
  std::size_t begin = 0;
  std::size_t end = 0;
  if (!Selection(begin, end)) {
    message_ = std::string("서식을 넣을 글을 먼저 선택함 (Shift+방향키나 ") +
               "Ctrl+B)";
    return;
  }
  FormatEdit edit;
  if (!ToggleFormat(buffer_.Text(), begin, end, mark, edit)) {
    message_ = "서식은 한 줄 안에서만 넣음";
    return;
  }
  // 바꾸기 명령 하나로 바꿔 한 번의 되돌리기로 되돌림
  history_.Seal();
  history_.Execute(
      std::make_unique<ReplaceCommand>(
          std::vector<std::size_t>{edit.position},
          buffer_.Text().substr(edit.position, edit.length), edit.text),
      buffer_);
  history_.Seal();
  modified_ = true;
  // 같은 글을 다시 선택해 두어 바로 다른 서식을 더하거나 끌 수 있게 함
  block_mode_ = false;
  anchor_ = edit.select_begin;
  cursor_ = edit.select_end;
  message_ = std::string(name) + (edit.removed ? " 끔" : " 켬") +
             " | Ctrl+Z 되돌리기";
}

void Editor::CycleAlign() {
  const std::u32string text = buffer_.Text();
  std::size_t line_begin = cursor_;
  while (line_begin > 0 && text[line_begin - 1] != U'\n') --line_begin;
  std::size_t line_end = text.find(U'\n', cursor_);
  if (line_end == std::u32string::npos) line_end = text.size();
  const Align next = NextAlign(AlignOf(text, line_begin, line_end).align);
  FormatEdit edit;
  if (!SetAlign(text, cursor_, next, edit)) return;
  // 바꾸기 명령 하나로 바꿔 한 번의 되돌리기로 되돌림
  history_.Seal();
  history_.Execute(
      std::make_unique<ReplaceCommand>(
          std::vector<std::size_t>{edit.position},
          text.substr(edit.position, edit.length), edit.text),
      buffer_);
  history_.Seal();
  modified_ = true;
  ClearSelection();
  cursor_ = edit.select_begin;
  const char* name = next == Align::kCenter  ? "가운데"
                     : next == Align::kRight ? "오른쪽"
                                             : "왼쪽";
  message_ = std::string("정렬: ") + name + " | Ctrl+Z 되돌리기";
}

void Editor::InsertPageBreak() {
  ClearSelection();
  const std::u32string text = buffer_.Text();
  // 넣기 명령 하나라 Ctrl+Z 한 번에 되돌림. 커서는 다음 쪽 처음으로 감
  history_.Seal();
  Insert(PageBreakInsertion(text, cursor_));
  history_.Seal();
  const std::u32string now = buffer_.Text();
  message_ = "쪽을 나눔 (" + std::to_string(PageOf(now, cursor_)) + "/" +
             std::to_string(PageStarts(now).size()) +
             "쪽) | Ctrl+Z 되돌리기";
}

void Editor::ReplaceAll() {
  if (query_.empty()) {
    message_ = "찾을 글이 없음. Tab으로 찾을 글 칸에 입력함";
    return;
  }
  std::vector<std::size_t> positions = FindAll(buffer_.Text(), query_);
  if (positions.empty()) {
    message_ = "찾지 못함";
    return;
  }
  const std::size_t count = positions.size();
  history_.Seal();
  ClearSelection();
  cursor_ = history_.Execute(std::make_unique<ReplaceCommand>(
                                 std::move(positions), query_, replacement_),
                             buffer_);
  history_.Seal();
  modified_ = true;
  message_ = std::to_string(count) + "곳을 모두 바꿈 | Ctrl+Z 되돌리기";
}

void Editor::Find(bool forward) {
  if (query_.empty()) {
    message_ = "찾을 글이 없음. Ctrl+F로 입력함";
    return;
  }
  const std::u32string text = buffer_.Text();
  std::size_t begin = 0;
  std::size_t end = 0;
  // 이전 찾기는 지금 선택한 글(앞서 찾은 글)의 앞에서부터 찾음
  const std::size_t before = Selection(begin, end) ? begin : cursor_;
  const std::optional<TextMatch> hit = forward
                                           ? FindNext(text, query_, cursor_)
                                           : FindPrevious(text, query_, before);
  if (!hit) {
    message_ = "찾지 못함";
    return;
  }
  history_.Seal();  // 찾아서 옮긴 뒤 입력한 글은 따로 되돌림
  block_mode_ = false;
  anchor_ = hit->position;
  cursor_ = hit->position + query_.size();
  message_ = std::to_string(CountMatches(text, query_)) + "개 중 " +
             std::to_string(MatchIndex(text, query_, hit->position)) +
             "번째";
  if (hit->wrapped) {
    message_ += forward ? " (처음부터 다시 찾음)" : " (끝에서부터 다시 찾음)";
  }
}

void Editor::OpenSimilar() {
  std::size_t begin = 0;
  std::size_t end = 0;
  const std::u32string text = buffer_.Text();
  ParagraphAt(text, cursor_, begin, end);
  if (begin == end) {
    message_ = "지금 문단이 비어 있음. 문단 안에서 Ctrl+L을 누름";
    return;
  }
  if (!assistant_) {
    assistant_ =
        std::make_unique<ReportAssistant>(reports_folder_, FileName(path_));
  }
  std::string error;
  similar_ = assistant_->FindSimilar(ToUtf8(text.substr(begin, end - begin)),
                                     kSimilarCount, error);
  similar_selected_ = 0;
  if (!error.empty()) {
    message_ = error;
    return;
  }
  if (similar_.empty()) {
    message_ = "비슷한 지난 기록이 없음 (" + reports_folder_ + ")";
    return;
  }
  similar_open_ = true;
  message_ = "비슷한 기록 " + std::to_string(similar_.size()) + "개 | " +
             kSimilarHelp;
}

bool Editor::DispatchSimilar(const Key& key) {
  switch (key.type) {
    case KeyType::kUp:
      if (similar_selected_ > 0) --similar_selected_;
      break;
    case KeyType::kDown:
      if (similar_selected_ + 1 < similar_.size()) ++similar_selected_;
      break;
    case KeyType::kEnter:
      InsertSimilar();
      return true;
    case KeyType::kEscape:
      CloseSimilar();
      message_ = "비슷한 기록 창을 닫음";
      return true;
    case KeyType::kCtrl:
      if (key.ch == 'L') {
        CloseSimilar();
        message_ = "비슷한 기록 창을 닫음";
        return true;
      }
      CloseSimilar();
      return false;
    default:
      CloseSimilar();  // 다른 키는 창을 닫고 평소처럼 처리함
      return false;
  }
  message_ = std::to_string(similar_selected_ + 1) + "/" +
             std::to_string(similar_.size()) + "번째 기록 | " + kSimilarHelp;
  return true;
}

void Editor::InsertSimilar() {
  CommitComposing();
  ClearSelection();
  const SimilarRecord record = similar_[similar_selected_];
  CloseSimilar();
  std::size_t begin = 0;
  std::size_t end = 0;
  ParagraphAt(buffer_.Text(), cursor_, begin, end);
  // 문단 사이에 넣으므로 빈 줄을 하나 두고 넣음. 한 번의 되돌리기로 지움
  const std::vector<CodePoint> quote = DecodeUtf8("\n\n" + QuoteRecord(record));
  history_.Seal();
  cursor_ = end;
  Insert(std::u32string(quote.begin(), quote.end()));
  history_.Seal();
  message_ = "인용함: " + record.source + " " +
             std::to_string(record.paragraph) + "번 문단 | Ctrl+Z 되돌리기";
}

void Editor::OpenDraft() {
  const std::u32string text = buffer_.Text();
  const std::string document = ToUtf8(text);
  std::size_t begin = 0;
  std::size_t end = 0;
  ParagraphAt(text, cursor_, begin, end);
  std::string type;
  if (TypeGuesser* guesser = Guesser();
      guesser && document.find_first_not_of(" \t\r\n") != std::string::npos) {
    type = ReportTypeValue(guesser->Guess(document));
  }
  const std::string query =
      DraftQuery(document, ToUtf8(text.substr(begin, end - begin)), type);
  if (query.find_first_not_of(" \t\r\n") == std::string::npos) {
    message_ = "증상이 없음. 증상 칸이나 지금 문단에 증상을 쓰고 Ctrl+N을 누름";
    return;
  }
  if (!assistant_) {
    assistant_ =
        std::make_unique<ReportAssistant>(reports_folder_, FileName(path_));
  }
  std::string error;
  draft_ = assistant_->DraftActions(query, document, true, error);
  draft_selected_ = 0;
  if (!error.empty()) {
    message_ = error;
    return;
  }
  if (draft_.sentences.empty()) {
    message_ = "고를 조치 문장이 없음 (" + reports_folder_ + ")";
    if (draft_.dropped > 0) {
      message_ += ", 바뀐 근거 " + std::to_string(draft_.dropped) + "개는 뺐음";
    }
    return;
  }
  draft_open_ = true;
  message_ = DraftMessage();
}

std::string Editor::DraftMessage() const {
  std::string message = std::to_string(draft_selected_ + 1) + "/" +
                        std::to_string(draft_.sentences.size()) +
                        "번째 조치 문장 | " + kDraftHelp;
  if (draft_.dropped > 0) {
    message += " | 바뀐 근거 " + std::to_string(draft_.dropped) + "개는 뺐음";
  }
  return message;
}

bool Editor::DispatchDraft(const Key& key) {
  switch (key.type) {
    case KeyType::kUp:
      if (draft_selected_ > 0) --draft_selected_;
      break;
    case KeyType::kDown:
      if (draft_selected_ + 1 < draft_.sentences.size()) ++draft_selected_;
      break;
    case KeyType::kEnter:
      InsertDraft();
      return true;
    case KeyType::kEscape:
      CloseDraft();
      message_ = "조치 초안 창을 닫음";
      return true;
    case KeyType::kCtrl:
      if (key.ch == 'N') {
        CloseDraft();
        message_ = "조치 초안 창을 닫음";
        return true;
      }
      CloseDraft();
      return false;
    default:
      CloseDraft();  // 다른 키는 창을 닫고 평소처럼 처리함
      return false;
  }
  message_ = DraftMessage();
  return true;
}

void Editor::InsertDraft() {
  CommitComposing();
  ClearSelection();
  const DraftSentence sentence = draft_.sentences[draft_selected_];
  CloseDraft();
  const std::u32string text = buffer_.Text();
  // 커서가 있는 줄 끝에 줄을 바꿔 넣음. 빈 줄이면 그 줄에 넣음
  std::size_t line_end = text.find(U'\n', cursor_);
  if (line_end == std::u32string::npos) line_end = text.size();
  std::size_t line_begin = cursor_;
  while (line_begin > 0 && text[line_begin - 1] != U'\n') --line_begin;
  const bool blank_line = line_begin == line_end;
  const std::vector<CodePoint> line =
      DecodeUtf8((blank_line ? "" : "\n") + DraftLine(sentence));
  history_.Seal();
  cursor_ = line_end;
  Insert(std::u32string(line.begin(), line.end()));
  history_.Seal();
  message_ = "조치 문장을 넣음: " + DraftCitation(sentence) +
             " | Ctrl+Z 되돌리기";
}

void Editor::CloseDraft() {
  draft_open_ = false;
  draft_selected_ = 0;
}

std::vector<std::string> Editor::DraftPane(int cols, int max_rows) const {
  std::vector<std::string> lines;
  if (!draft_open_ || max_rows <= 0) return lines;
  lines.push_back(
      FitWidth("── 조치 초안 (질의: " + OneLine(draft_.query) + ") ──", cols));
  for (std::size_t i = 0; i < draft_.sentences.size(); ++i) {
    const DraftSentence& sentence = draft_.sentences[i];
    const bool selected = i == draft_selected_;
    const std::string title =
        FitWidth(std::string(selected ? "▶ " : "  ") + std::to_string(i + 1) +
                     ". " + sentence.text,
                 cols);
    lines.push_back(selected ? ansi::Reverse() + title + ansi::Reset()
                             : title);
    // 관련도가 낮은 문장도 3개를 채우려고 나올 수 있어 관련도를 함께 보여 줌
    lines.push_back("    " + FitWidth(DraftCitation(sentence) + "  관련 " +
                                          Score(sentence.relevance),
                                      cols - 4));
  }
  if (static_cast<int>(lines.size()) > max_rows) {
    lines.resize(static_cast<std::size_t>(max_rows));
  }
  return lines;
}

void Editor::OpenVersions() {
  std::string error;
  std::vector<VersionInfo> list;
  if (!version_store_.List(list, error)) {
    message_ = error;
    return;
  }
  if (list.empty()) {
    message_ = "남긴 버전이 없음. Ctrl+S로 저장하면 버전이 남음";
    return;
  }
  // 창을 열 때마다 해시 체인과 파일 해시를 검사해 바뀐 버전을 표시함
  VerifyReport report;
  if (!version_store_.Verify(report, error)) {
    message_ = error;
    return;
  }
  versions_.assign(list.rbegin(), list.rend());
  version_states_.clear();
  for (auto it = report.checks.rbegin(); it != report.checks.rend(); ++it) {
    version_states_.push_back(it->state);
  }
  version_selected_ = 0;
  versions_open_ = true;
  message_ = "버전 " + std::to_string(versions_.size()) + "개 | ";
  if (!report.ok()) {
    message_ += std::to_string(report.first_broken) + "번 버전부터 맞지 않음 | ";
  }
  message_ += kVersionHelp;
}

bool Editor::DispatchVersions(const Key& key) {
  switch (key.type) {
    case KeyType::kUp:
      if (version_selected_ > 0) --version_selected_;
      break;
    case KeyType::kDown:
      if (version_selected_ + 1 < versions_.size()) ++version_selected_;
      break;
    case KeyType::kEnter:
      RestoreVersion();
      return true;
    case KeyType::kEscape:
      CloseVersions();
      message_ = "버전 창을 닫음";
      return true;
    case KeyType::kCtrl:
      CloseVersions();
      if (key.ch == 'O') {
        message_ = "버전 창을 닫음";
        return true;
      }
      return false;
    default:
      CloseVersions();  // 다른 키는 창을 닫고 평소처럼 처리함
      return false;
  }
  const VersionInfo& info = versions_[version_selected_];
  message_ = std::to_string(info.number) + "번 버전 (" + info.time + ") | " +
             kVersionHelp;
  return true;
}

void Editor::RestoreVersion() {
  CommitComposing();
  ClearSelection();
  const VersionInfo info = versions_[version_selected_];
  CloseVersions();
  std::u32string text;
  std::string error;
  if (version_store_.Load(info.number, text, error) != VersionResult::kOk) {
    message_ = "되돌리지 못함. " + error;
    return;
  }
  const std::u32string current = buffer_.Text();
  if (text == current) {
    message_ = std::to_string(info.number) + "번 버전과 지금 문서가 같음";
    return;
  }
  // 문서 전체를 한 번에 바꾸는 명령 하나라 Ctrl+Z 한 번에 돌아옴
  history_.Seal();
  history_.Execute(std::make_unique<ReplaceCommand>(
                       std::vector<std::size_t>{0}, current, text),
                   buffer_);
  history_.Seal();
  cursor_ = 0;
  top_row_ = 0;
  modified_ = true;
  message_ = std::to_string(info.number) + "번 버전(" + info.time +
             ")으로 되돌림 | Ctrl+Z 취소 | Ctrl+S 저장";
}

void Editor::CloseVersions() {
  versions_open_ = false;
  versions_.clear();
  version_states_.clear();
  version_selected_ = 0;
}

std::vector<std::string> Editor::VersionPane(int cols, int max_rows) const {
  std::vector<std::string> lines;
  if (!versions_open_ || max_rows <= 0) return lines;
  lines.push_back(FitWidth("── 버전 (" + version_store_.folder() + ") ──",
                           cols));
  // 고른 줄이 보이도록 창 높이에 맞춰 목록을 내려 보여 줌
  const std::size_t rows = static_cast<std::size_t>(max_rows - 1);
  std::size_t first = 0;
  if (rows > 0 && version_selected_ >= rows) {
    first = version_selected_ - rows + 1;
  }
  for (std::size_t i = first; i < versions_.size() && i < first + rows; ++i) {
    const VersionInfo& info = versions_[i];
    const bool selected = i == version_selected_;
    std::string mark;
    if (i < version_states_.size() &&
        version_states_[i] != VersionState::kOk) {
      mark = std::string("  [") + StateName(version_states_[i]) + "]";
    }
    const std::string line = FitWidth(
        std::string(selected ? "▶ " : "  ") + std::to_string(info.number) +
            "번  " + info.time + "  " + std::to_string(info.chars) + "자  " +
            info.hash.substr(0, 8) + mark,
        cols);
    lines.push_back(selected ? ansi::Reverse() + line + ansi::Reset() : line);
  }
  return lines;
}

void Editor::CloseSimilar() {
  similar_open_ = false;
  similar_.clear();
  similar_selected_ = 0;
}

std::vector<std::string> Editor::SimilarPane(int cols, int max_rows) const {
  std::vector<std::string> lines;
  if (!similar_open_ || max_rows <= 0) return lines;
  lines.push_back(FitWidth("── 비슷한 지난 기록 (" + reports_folder_ + ") ──",
                           cols));
  for (std::size_t i = 0; i < similar_.size(); ++i) {
    const SimilarRecord& record = similar_[i];
    const bool selected = i == similar_selected_;
    const std::string title = FitWidth(
        std::string(selected ? "▶ " : "  ") + std::to_string(i + 1) + ". " +
            record.source + " " + std::to_string(record.paragraph) +
            "번 문단 (점수 " + Score(record.score) + ")",
        cols);
    lines.push_back(selected ? ansi::Reverse() + title + ansi::Reset()
                             : title);
    lines.push_back("    " + FitWidth(OneLine(record.text), cols - 4));
  }
  if (static_cast<int>(lines.size()) > max_rows) {
    lines.resize(static_cast<std::size_t>(max_rows));
  }
  return lines;
}

bool Editor::Selection(std::size_t& begin, std::size_t& end) const {
  if (!anchor_ || *anchor_ == cursor_) return false;
  begin = std::min(*anchor_, cursor_);
  end = std::max(*anchor_, cursor_);
  return true;
}

bool Editor::EraseSelection() {
  std::size_t begin = 0;
  std::size_t end = 0;
  const bool selected = Selection(begin, end);
  ClearSelection();
  if (!selected) return false;
  history_.Seal();  // 블록 지우기는 한 단계로 따로 둠
  Erase(begin, end - begin);
  return true;
}

void Editor::ClearSelection() {
  anchor_.reset();
  block_mode_ = false;
}

void Editor::Copy(bool cut) {
  std::size_t begin = 0;
  std::size_t end = 0;
  if (!Selection(begin, end)) {
    message_ = "선택한 글이 없음. Shift+방향키나 Ctrl+B로 선택함";
    return;
  }
  clipboard_ = buffer_.Text().substr(begin, end - begin);
  if (cut) {
    EraseSelection();
  } else {
    ClearSelection();
  }
  message_ = std::to_string(clipboard_.size()) +
             (cut ? "자 잘라냄" : "자 복사함") + " | Ctrl+V 붙여넣기";
}

void Editor::Paste() {
  if (clipboard_.empty()) {
    message_ = "붙여넣을 글이 없음";
    return;
  }
  EraseSelection();
  Insert(clipboard_);
}

std::string Editor::SelectedText() const {
  std::size_t begin = 0;
  std::size_t end = 0;
  if (!Selection(begin, end)) return "";
  return ToUtf8(buffer_.Text().substr(begin, end - begin));
}

void Editor::Insert(const std::u32string& text) {
  if (text.empty()) return;
  cursor_ = history_.Execute(std::make_unique<InsertCommand>(cursor_, text),
                             buffer_);
  modified_ = true;
}

void Editor::Erase(std::size_t position, std::size_t count) {
  if (count == 0 || position >= buffer_.Length()) return;
  std::u32string erased = buffer_.Text().substr(position, count);
  cursor_ = history_.Execute(
      std::make_unique<EraseCommand>(position, std::move(erased), cursor_),
      buffer_);
  modified_ = true;
}

void Editor::UndoOrRedo(bool redo) {
  // 조합 중이던 글자는 CommitComposing으로 이미 문서에 들어가 함께 되돌려짐
  ClearSelection();
  const bool done = redo ? history_.Redo(buffer_, cursor_)
                         : history_.Undo(buffer_, cursor_);
  if (done) {
    modified_ = true;
    message_ = redo ? "다시 실행함" : "되돌림";
  } else {
    message_ = redo ? "다시 실행할 것이 없음" : "되돌릴 것이 없음";
  }
}

void Editor::CommitComposing() {
  std::vector<CodePoint> done;
  composer_.Commit(done);
  Insert(std::u32string(done.begin(), done.end()));
}

void Editor::Save() {
  std::string error;
  const std::u32string text = buffer_.Text();
  if (SaveDocument(path_, text, error)) {
    modified_ = false;
    message_ = "저장함: " + FileName(path_);
    // 저장한 본문을 버전으로도 남김. 지난 버전과 같으면 새로 남기지 않음
    VersionInfo version;
    std::string version_error;
    const VersionResult saved = version_store_.Save(
        text, report_time_.empty() ? CurrentReportTime() : report_time_,
        version, version_error);
    if (saved == VersionResult::kOk) {
      message_ += " (" + std::to_string(version.number) + "번 버전)";
    } else if (saved != VersionResult::kUnchanged) {
      message_ += " | 버전을 남기지 못함. " + version_error;
    }
    // 저장한 문서가 새 기준이 되므로 입력 기록을 비우고 다시 셈
    buffer_.TakeChanges();
    if (journal_.is_open() && !journal_.Restart(error)) {
      message_ += " | 입력 기록 실패. " + error;
    }
  } else {
    message_ = "저장 실패. " + error;
  }
}

void Editor::MoveVertically(int lines) {
  const std::u32string text = buffer_.Text();
  // 짧은 줄을 지나도 처음 출발한 화면 칸으로 돌아오도록 칸을 기억해 둠
  if (goal_column_ < 0) goal_column_ = ColumnOf(text, cursor_);
  cursor_ = MoveLines(text, cursor_, lines, goal_column_);
}

Editor::View Editor::Draw(ScreenSize size) {
  const int cols = std::max(10, size.cols);
  // 비슷한 기록 창은 상태 표시줄 위에 두고, 문서 줄을 적어도 1줄 남김
  const int pane_rows = std::max(0, size.rows - 2);
  const std::vector<std::string> pane =
      versions_open_
          ? VersionPane(cols, std::min(pane_rows, kVersionRows + 1))
          : draft_open_ ? DraftPane(cols, pane_rows)
                        : SimilarPane(cols, pane_rows);
  const int text_rows =
      std::max(1, size.rows - 1 - static_cast<int>(pane.size()));

  // 조합 중인 글자는 버퍼에 넣지 않고 커서 자리에 끼워서 보여 줌.
  // 상태 표시줄은 끼우기 전의 버퍼 글로 만들어, 글을 다시 꺼내지 않음
  std::u32string shown = buffer_.Text(1);
  const std::string status = StatusBar(cols, TypeLabel(shown), shown);
  const CodePoint composing = composer_.Composing();
  if (composing != 0) shown.insert(cursor_, 1, composing);
  const std::size_t caret = cursor_ + (composing != 0 ? 1 : 0);

  const std::vector<Row> rows = WrapRows(shown, cols);
  std::size_t cursor_row = 0;
  while (cursor_row + 1 < rows.size() && rows[cursor_row + 1].begin <= caret) {
    ++cursor_row;
  }
  // 커서가 화면 밖으로 나가지 않게 보이는 범위를 옮김
  if (cursor_row < top_row_) top_row_ = cursor_row;
  if (cursor_row >= top_row_ + static_cast<std::size_t>(text_rows)) {
    top_row_ = cursor_row - static_cast<std::size_t>(text_rows) + 1;
  }

  // 선택한 블록은 글자색과 배경색을 바꿔(반전) 보여 줌.
  // 블록을 선택하는 동안에는 조합 중인 글자가 없으므로 위치가 밀리지 않음.
  std::size_t select_begin = 0;
  std::size_t select_end = 0;
  if (composing != 0 || !Selection(select_begin, select_end)) {
    select_begin = select_end = 0;
  }

  // 서식 표시(**, __)는 흐리게, 그 안쪽 글은 굵게·밑줄로 보여 줌
  const std::vector<std::uint8_t> styles = StyleMap(shown);
  const std::vector<int> pads = AlignPads(shown, rows, cols);

  View view;
  for (int screen_row = 0; screen_row < text_rows; ++screen_row) {
    const std::size_t index = top_row_ + static_cast<std::size_t>(screen_row);
    std::string line;
    if (index < rows.size()) {
      line.assign(static_cast<std::size_t>(pads[index]), ' ');
      bool reversed = false;
      std::uint8_t style = kStylePlain;  // 지금 켜 둔 서식
      for (std::size_t i = rows[index].begin; i < rows[index].end; ++i) {
        const bool selected = i >= select_begin && i < select_end;
        if (selected != reversed) {
          line += selected ? "\x1b[7m" : "\x1b[27m";
          reversed = selected;
        }
        line += StyleChange(style, styles[i]);
        style = styles[i];
        const bool underline = composing != 0 && i == cursor_;
        if (underline && (style & kStyleUnderline) == 0) {
          line += "\x1b[4m";  // 조합 중인 글자에 밑줄
        }
        AppendUtf8(shown[i], line);
        if (underline && (style & kStyleUnderline) == 0) line += "\x1b[24m";
      }
      line += StyleChange(style, kStylePlain);
      if (reversed) line += "\x1b[27m";
      // 쪽 나눔 줄은 남은 폭을 흐린 선으로 채워 쪽 경계를 보여 줌
      if (IsBreakRow(shown, rows[index])) {
        const int rest =
            cols - WidthOf(shown, rows[index].begin, rows[index].end);
        if (rest > 1) {
          line += " \x1b[2m" +
                  std::string(static_cast<std::size_t>(rest - 1), '-') +
                  "\x1b[22m";
        }
      }
    }
    view.lines.push_back(line);
  }
  view.lines.insert(view.lines.end(), pane.begin(), pane.end());
  view.lines.push_back(status);
  view.cursor_row = static_cast<int>(cursor_row - top_row_) + 1;
  view.cursor_col = std::min(
      cols,
      pads[cursor_row] + WidthOf(shown, rows[cursor_row].begin, caret) + 1);
  return view;
}

std::string Editor::StatusBar(int cols, const std::string& type,
                              const std::u32string& text) const {
  const auto line = 1 + std::count(text.begin(),
                                   text.begin() +
                                       static_cast<std::ptrdiff_t>(cursor_),
                                   U'\n');
  const int column = ColumnOf(text, cursor_) + 1;

  const std::string mode = std::string(hangul_mode_ ? "[한글]" : "[영문]") +
                           "  ";
  const std::string place =
      std::to_string(line) + "줄 " + std::to_string(column) + "칸 ";
  std::string right = mode + place;
  // 쪽 번호·쪽 수와 글자 수(표시 글자 뺌)는 왼쪽 안내가 보일 자리(40칸)를
  // 남길 수 있을 때만 보여 줌
  const std::string counts =
      std::to_string(PageOf(text, cursor_)) + "/" +
      std::to_string(PageStarts(text).size()) + "쪽 " +
      std::to_string(CountChars(text).with_spaces) + "자  ";
  if (DisplayWidth(right) + DisplayWidth(counts) + 40 <= cols) {
    right = mode + counts + place;
  }
  // 유형은 왼쪽 안내가 보일 자리(20칸)를 남길 수 있을 때만 보여 줌
  const std::string shown_type = "[" + type + "]  ";
  if (!type.empty() &&
      DisplayWidth(shown_type) + DisplayWidth(right) + 20 <= cols) {
    right = shown_type + right;
  }
  std::string left = " 터독터독 | " + FileName(path_);
  if (modified_) left += " (수정됨)";
  if (!message_.empty()) left += " | " + message_;

  const int right_width = DisplayWidth(right);
  left = FitWidth(left, std::max(0, cols - right_width));
  const int gap = cols - DisplayWidth(left) - right_width;
  std::string bar = left + std::string(static_cast<std::size_t>(
                                           std::max(0, gap)), ' ') + right;
  return ansi::Reverse() + FitWidth(bar, cols) + ansi::Reset();
}

std::string Editor::Text() const {
  std::u32string shown = buffer_.Text();
  const CodePoint composing = composer_.Composing();
  if (composing != 0) shown.insert(cursor_, 1, composing);
  return ToUtf8(shown);
}

}  // namespace terdoc
