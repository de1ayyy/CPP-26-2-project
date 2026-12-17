// 편집 화면의 키 처리와 화면 그리기를 확인함.

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "ai/text_classifier.h"
#include "edit/editor.h"
#include "file/command_record.h"
#include "file/document_file.h"
#include "file/input_journal.h"
#include "file/version_store.h"
#include "terminal/key.h"
#include "test_runner.h"
#include "text/utf8.h"

using terdoc::Editor;
using terdoc::Key;
using terdoc::KeyType;

namespace {

// 글자 키를 차례로 누름
void Type(Editor& editor, const std::string& keys) {
  for (terdoc::CodePoint ch : terdoc::DecodeUtf8(keys)) {
    editor.HandleKey(Key::Char(ch));
  }
}

void Press(Editor& editor, KeyType type, int times = 1) {
  for (int i = 0; i < times; ++i) editor.HandleKey(Key::Of(type));
}

bool Contains(const std::string& text, const std::string& part) {
  return text.find(part) != std::string::npos;
}

std::string TempPath(const std::string& name) {
  return (std::filesystem::temp_directory_path() /
          std::filesystem::u8path(name))
      .u8string();
}

// Ctrl+S로 남긴 버전 폴더를 지움
void RemoveVersions(const std::string& path) {
  std::error_code ignored;
  std::filesystem::remove_all(std::filesystem::u8path(path + ".versions"),
                              ignored);
}

}  // namespace

TEST(Editor, ComposesHangulFromLatinKeys) {
  Editor editor("문서.tdoc");
  EXPECT_TRUE(editor.hangul_mode());
  Type(editor, "dkssudgktpdy");
  EXPECT_EQ(editor.Text(), std::string("안녕하세요"));
}

TEST(Editor, TogglesHangulAndEnglish) {
  Editor editor("문서.tdoc");
  editor.HandleKey(Key::Ctrl('K'));
  EXPECT_FALSE(editor.hangul_mode());
  Type(editor, "web-01 ");
  editor.HandleKey(Key::Ctrl('K'));
  Type(editor, "rk");
  EXPECT_EQ(editor.Text(), std::string("web-01 가"));
}

TEST(Editor, AcceptsHangulFromOperatingSystem) {
  Editor editor("문서.tdoc");
  Type(editor, "장애 보고서");  // 운영체제 입력기가 완성해서 보낸 글자
  EXPECT_EQ(editor.Text(), std::string("장애 보고서"));
}

TEST(Editor, BackspaceRemovesJamoThenCharacter) {
  Editor editor("문서.tdoc");
  Type(editor, "gks");
  Press(editor, KeyType::kBackspace);
  EXPECT_EQ(editor.Text(), std::string("하"));
  Press(editor, KeyType::kBackspace);
  EXPECT_EQ(editor.Text(), std::string("ㅎ"));
  Press(editor, KeyType::kBackspace);
  EXPECT_EQ(editor.Text(), std::string(""));
  Type(editor, "rk1");  // 숫자를 누르면 조합 중인 '가'가 완성됨
  Press(editor, KeyType::kBackspace);
  Press(editor, KeyType::kBackspace);
  EXPECT_EQ(editor.Text(), std::string(""));
}

TEST(Editor, MovesCursorBetweenLines) {
  Editor editor("문서.tdoc");
  editor.HandleKey(Key::Ctrl('K'));
  Type(editor, "ab");
  Press(editor, KeyType::kEnter);
  Type(editor, "cd");
  Press(editor, KeyType::kUp);
  Type(editor, "x");
  EXPECT_EQ(editor.Text(), std::string("abx\ncd"));
  Press(editor, KeyType::kHome);
  Type(editor, "y");
  Press(editor, KeyType::kDown);
  Press(editor, KeyType::kEnd);
  Type(editor, "z");
  EXPECT_EQ(editor.Text(), std::string("yabx\ncdz"));
  Press(editor, KeyType::kLeft, 3);
  Press(editor, KeyType::kDelete);
  EXPECT_EQ(editor.Text(), std::string("yabx\ndz"));
}

TEST(Editor, WrapsLongLinesByDisplayWidth) {
  Editor editor("문서.tdoc");
  Type(editor, "가나다라마바");  // 한글은 2칸씩 12칸
  const Editor::View view = editor.Draw({5, 10});
  EXPECT_EQ(view.lines.size(), 5u);
  EXPECT_EQ(view.lines[0], std::string("가나다라마"));
  EXPECT_EQ(view.lines[1], std::string("바"));
  EXPECT_EQ(view.cursor_row, 2);
  EXPECT_EQ(view.cursor_col, 3);
}

TEST(Editor, UnderlinesComposingCharacter) {
  Editor editor("문서.tdoc");
  Type(editor, "rk");
  const Editor::View view = editor.Draw({5, 20});
  EXPECT_EQ(view.lines[0], std::string("\x1b[4m가\x1b[24m"));
  EXPECT_EQ(view.cursor_col, 3);
}

TEST(Editor, ShowsStatusBar) {
  Editor editor("보고서/장애보고서.tdoc");
  Type(editor, "rk");
  const Editor::View view = editor.Draw({6, 60});
  const std::string& status = view.lines.back();
  EXPECT_TRUE(Contains(status, "장애보고서.tdoc"));
  EXPECT_TRUE(Contains(status, "[한글]"));
  EXPECT_TRUE(Contains(status, "1줄 1칸"));
  EXPECT_TRUE(Contains(status, "(수정됨)"));
  EXPECT_EQ(terdoc::DisplayWidth(status.substr(4, status.size() - 8)), 60);
}

TEST(Editor, AsksBeforeQuittingWithUnsavedChanges) {
  Editor saved("문서.tdoc");
  EXPECT_FALSE(saved.HandleKey(Key::Ctrl('Q')));

  Editor editor("문서.tdoc");
  Type(editor, "a");
  EXPECT_TRUE(editor.HandleKey(Key::Ctrl('Q')));  // 한 번은 경고만 함
  EXPECT_FALSE(editor.message().empty());
  EXPECT_FALSE(editor.HandleKey(Key::Ctrl('Q')));
}

TEST(Editor, SavesAndOpensDocument) {
  const std::string path = TempPath("terdoc_editor_test.tdoc");
  std::filesystem::remove(std::filesystem::u8path(path));
  RemoveVersions(path);
  {
    Editor editor(path);
    std::string error;
    EXPECT_TRUE(editor.Open(error));  // 없는 파일은 새 문서로 시작
    Type(editor, "wkddo qhrhtj");
    editor.HandleKey(Key::Ctrl('S'));
    EXPECT_FALSE(editor.modified());
    EXPECT_TRUE(Contains(editor.message(), "저장함"));
  }
  {
    Editor reopened(path);
    std::string error;
    EXPECT_TRUE(reopened.Open(error));
    EXPECT_EQ(reopened.Text(), std::string("장애 보고서"));
  }  // Windows는 열린 파일을 지울 수 없으므로 편집기를 먼저 닫음
  std::filesystem::remove(std::filesystem::u8path(path));
  std::filesystem::remove(std::filesystem::u8path(path + ".journal"));
  RemoveVersions(path);
}

namespace {

// 입력 기록 테스트용 문서 경로. 시작할 때 문서와 기록 파일을 지움.
std::string FreshDocument(const std::string& name) {
  const std::string path = TempPath(name);
  std::filesystem::remove(std::filesystem::u8path(path));
  std::filesystem::remove(std::filesystem::u8path(path + ".journal"));
  RemoveVersions(path);
  return path;
}

std::vector<terdoc::JournalRecord> JournalOf(const Editor& editor) {
  std::vector<terdoc::JournalRecord> records;
  EXPECT_TRUE(terdoc::ReadJournal(editor.JournalPath(), records) ==
              terdoc::JournalReadResult::kOk);
  return records;
}

bool Exists(const std::string& path) {
  return std::filesystem::exists(std::filesystem::u8path(path));
}

}  // namespace

TEST(Editor, WritesEveryChangeToJournal) {
  const std::string path = FreshDocument("terdoc_journal_test.tdoc");
  Editor editor(path);
  std::string error;
  EXPECT_TRUE(editor.Open(error));
  EXPECT_TRUE(editor.journaling());
  EXPECT_TRUE(JournalOf(editor).empty());  // 머리말만 있음

  editor.HandleKey(Key::Ctrl('K'));  // 영문
  Type(editor, "ab");
  Press(editor, KeyType::kBackspace);
  editor.HandleKey(Key::Ctrl('Z'));  // 되돌린 일도 기록함 (b를 다시 넣음)
  const std::vector<terdoc::JournalRecord> records = JournalOf(editor);
  EXPECT_EQ(records.size(), std::size_t{4});
  EXPECT_TRUE(records[0].op == terdoc::JournalOp::kInsert);
  EXPECT_EQ(records[0].value, std::uint32_t{'a'});
  EXPECT_EQ(records[1].position, std::uint64_t{1});
  EXPECT_TRUE(records[2].op == terdoc::JournalOp::kErase);
  EXPECT_EQ(records[2].position, std::uint64_t{1});
  EXPECT_EQ(records[2].value, std::uint32_t{1});
  EXPECT_EQ(records[3].value, std::uint32_t{'b'});
  EXPECT_EQ(records[3].sequence, std::uint32_t{3});

  // 조합 중인 한글은 글자가 끝나야 기록함
  editor.HandleKey(Key::Ctrl('K'));
  Type(editor, "gks");
  EXPECT_EQ(JournalOf(editor).size(), std::size_t{4});
  Press(editor, KeyType::kRight);
  EXPECT_EQ(JournalOf(editor).back().value, std::uint32_t{U'한'});

  editor.HandleKey(Key::Ctrl('Q'));  // 저장하지 않았으므로 한 번 더 물음
  EXPECT_TRUE(Exists(editor.JournalPath()));
  EXPECT_FALSE(editor.HandleKey(Key::Ctrl('Q')));
  EXPECT_FALSE(Exists(editor.JournalPath()));  // 정상 종료하면 지움
}

TEST(Editor, ClearsJournalAfterSave) {
  const std::string path = FreshDocument("terdoc_journal_save.tdoc");
  {
    Editor editor(path);
    std::string error;
    EXPECT_TRUE(editor.Open(error));
    editor.HandleKey(Key::Ctrl('K'));
    Type(editor, "abc");
    editor.HandleKey(Key::Ctrl('S'));
    EXPECT_TRUE(JournalOf(editor).empty());  // 저장한 문서가 새 기준
    Type(editor, "d");
    const std::vector<terdoc::JournalRecord> records = JournalOf(editor);
    EXPECT_EQ(records.size(), std::size_t{1});
    EXPECT_EQ(records[0].position, std::uint64_t{3});
    EXPECT_EQ(records[0].sequence, std::uint32_t{0});
  }
  std::filesystem::remove(std::filesystem::u8path(path + ".journal"));
  std::filesystem::remove(std::filesystem::u8path(path));
  RemoveVersions(path);
}

TEST(Editor, RecoversJournalLeftByCrash) {
  const std::string path = FreshDocument("terdoc_journal_left.tdoc");
  std::string error;
  EXPECT_TRUE(terdoc::SaveDocument(path, U"보고서", error));
  {  // 저장 뒤 입력하다가 강제 종료된 것처럼 기록 파일만 남김
    std::vector<terdoc::JournalRecord> left =
        terdoc::InsertRecords(0, U"장애 ", 0);
    terdoc::JournalRecord erase;
    erase.op = terdoc::JournalOp::kErase;
    erase.position = 2;
    erase.value = 1;
    erase.sequence = 3;
    left.push_back(erase);  // 공백 지움
    EXPECT_TRUE(terdoc::AppendJournal(path + ".journal", left, error));
  }
  {
    Editor editor(path);
    EXPECT_TRUE(editor.Open(error));
    EXPECT_EQ(editor.Text(), std::string("장애보고서"));
    EXPECT_TRUE(editor.modified());
    EXPECT_TRUE(Contains(editor.message(), "입력 4개를 복구함"));
    EXPECT_TRUE(editor.journaling());  // 남은 기록에 이어서 씀
    Type(editor, "Q");  // 커서는 마지막으로 바꾼 곳 (장애 뒤)
    EXPECT_EQ(editor.Text(), std::string("장애ㅃ보고서"));
    Press(editor, KeyType::kRight);  // 조합을 끝내 기록에 넣음
    EXPECT_EQ(JournalOf(editor).size(), std::size_t{5});
  }  // 저장하지 않고 다시 꺼짐
  {
    Editor editor(path);
    EXPECT_TRUE(editor.Open(error));  // 복구한 내용과 이어 쓴 내용 모두 복구
    EXPECT_EQ(editor.Text(), std::string("장애ㅃ보고서"));
    editor.HandleKey(Key::Ctrl('S'));
    EXPECT_TRUE(JournalOf(editor).empty());
    EXPECT_FALSE(editor.HandleKey(Key::Ctrl('Q')));
  }
  std::u32string saved;
  EXPECT_TRUE(terdoc::LoadDocument(path, saved) == terdoc::LoadResult::kOk);
  EXPECT_TRUE(saved == U"장애ㅃ보고서");
  EXPECT_FALSE(Exists(path + ".journal"));
  std::filesystem::remove(std::filesystem::u8path(path));
  RemoveVersions(path);
}

TEST(Editor, KeepsUnmatchedJournalAsBackup) {
  const std::string path = FreshDocument("terdoc_journal_bad.tdoc");
  std::string error;
  // 새 문서인데 기록은 10번째 글자 뒤에 넣으라고 함 (맞지 않음)
  EXPECT_TRUE(terdoc::AppendJournal(path + ".journal",
                                    terdoc::InsertRecords(10, U"a", 0),
                                    error));
  {
    Editor editor(path);
    EXPECT_TRUE(editor.Open(error));
    EXPECT_EQ(editor.Text(), std::string(""));
    EXPECT_TRUE(Contains(editor.message(), ".bak"));
    EXPECT_TRUE(Exists(path + ".journal.bak"));
    EXPECT_TRUE(JournalOf(editor).empty());  // 맞지 않는 기록은 잘라 냄
    EXPECT_FALSE(editor.HandleKey(Key::Ctrl('Q')));
  }
  std::filesystem::remove(std::filesystem::u8path(path + ".journal.bak"));

  // 터독터독 기록이 아닌 파일은 건드리지 않음
  {
    std::ofstream other(std::filesystem::u8path(path + ".journal"));
    other << "not a journal";
  }
  {
    Editor editor(path);
    EXPECT_TRUE(editor.Open(error));
    EXPECT_FALSE(editor.journaling());
    EXPECT_TRUE(Contains(editor.message(), "이번에는 기록하지 않음"));
    editor.HandleKey(Key::Ctrl('Q'));
  }
  EXPECT_TRUE(Exists(path + ".journal"));
  std::filesystem::remove(std::filesystem::u8path(path + ".journal"));
}

TEST(Editor, RefusesOtherFileFormats) {
  const std::string path = TempPath("terdoc_editor_test.txt");
  std::string error;
  terdoc::SaveDocument(path, U"", error);
  {
    // 형식 줄을 지워 일반 텍스트 파일로 만듦
    std::filesystem::resize_file(std::filesystem::u8path(path), 0);
  }
  Editor editor(path);
  EXPECT_FALSE(editor.Open(error));
  EXPECT_TRUE(Contains(error, "터독터독 문서"));
  std::filesystem::remove(std::filesystem::u8path(path));
}

TEST(Editor, KeepsColumnWhenMovingThroughShortLine) {
  Editor editor("문서.tdoc");
  Type(editor, "장애 보고서");  // 11칸
  Press(editor, KeyType::kEnter);
  Type(editor, "1");
  Press(editor, KeyType::kEnter);
  Type(editor, "원인 분석 결과");
  Press(editor, KeyType::kUp, 2);  // 짧은 줄을 지나 첫 줄로
  EXPECT_EQ(editor.Draw({6, 40}).cursor_col, 12);
  Press(editor, KeyType::kHome);
  Press(editor, KeyType::kRight, 2);  // '장애' 뒤 5칸
  Press(editor, KeyType::kDown, 2);
  Type(editor, "9");
  EXPECT_EQ(editor.Text(), std::string("장애 보고서\n1\n원인9 분석 결과"));
}

TEST(Editor, MovesByWordAndToDocumentEnds) {
  Editor editor("문서.tdoc");
  editor.HandleKey(Key::Ctrl('K'));
  Type(editor, "disk full on web-01");
  editor.HandleKey(Key::CtrlOf(KeyType::kLeft));
  Type(editor, "[");
  editor.HandleKey(Key::CtrlOf(KeyType::kHome));
  editor.HandleKey(Key::CtrlOf(KeyType::kRight));
  Type(editor, "!");
  EXPECT_EQ(editor.Text(), std::string("disk !full on [web-01"));
  Press(editor, KeyType::kEnter);
  editor.HandleKey(Key::CtrlOf(KeyType::kEnd));
  Type(editor, ".");
  EXPECT_EQ(editor.Text(), std::string("disk !\nfull on [web-01."));
}

TEST(Editor, SelectsWithShiftAndCopiesAndPastes) {
  Editor editor("문서.tdoc");
  Type(editor, "장애 보고서");
  Press(editor, KeyType::kHome);
  editor.HandleKey(Key::ShiftOf(KeyType::kRight));
  editor.HandleKey(Key::ShiftOf(KeyType::kRight));
  EXPECT_EQ(editor.SelectedText(), std::string("장애"));
  EXPECT_TRUE(Contains(editor.message(), "블록 2자"));
  editor.HandleKey(Key::Ctrl('C'));
  EXPECT_EQ(editor.SelectedText(), std::string(""));
  editor.HandleKey(Key::CtrlOf(KeyType::kEnd));
  Type(editor, " ");
  editor.HandleKey(Key::Ctrl('V'));
  EXPECT_EQ(editor.Text(), std::string("장애 보고서 장애"));
  EXPECT_TRUE(editor.modified());
}

TEST(Editor, CutsWithBlockModeAndReplacesSelection) {
  Editor editor("문서.tdoc");
  Type(editor, "원인 분석 결과");
  Press(editor, KeyType::kHome);
  editor.HandleKey(Key::Ctrl('B'));  // Shift가 안 되는 터미널을 위한 블록 모드
  Press(editor, KeyType::kRight, 3);
  editor.HandleKey(Key::Ctrl('X'));
  EXPECT_EQ(editor.Text(), std::string("분석 결과"));
  Press(editor, KeyType::kEnd);
  editor.HandleKey(Key::Ctrl('V'));
  EXPECT_EQ(editor.Text(), std::string("분석 결과원인 "));
  // 전체를 선택하고 입력하면 선택한 글이 새 글로 바뀜
  editor.HandleKey(Key::Ctrl('A'));
  Type(editor, "rk");
  EXPECT_EQ(editor.Text(), std::string("가"));
}

TEST(Editor, BackspaceAndEscapeWithSelection) {
  Editor editor("문서.tdoc");
  Type(editor, "123456");
  editor.HandleKey(Key::ShiftOf(KeyType::kLeft));
  editor.HandleKey(Key::ShiftOf(KeyType::kLeft));
  Press(editor, KeyType::kBackspace);  // 선택한 두 글자만 지움
  EXPECT_EQ(editor.Text(), std::string("1234"));
  editor.HandleKey(Key::ShiftOf(KeyType::kHome));
  Press(editor, KeyType::kEscape);
  EXPECT_EQ(editor.SelectedText(), std::string(""));
  editor.HandleKey(Key::Ctrl('V'));  // 복사한 글이 없으면 안내만 함
  EXPECT_EQ(editor.Text(), std::string("1234"));
  EXPECT_TRUE(Contains(editor.message(), "붙여넣을 글이 없음"));
}

TEST(Editor, DrawsSelectionReversed) {
  Editor editor("문서.tdoc");
  Type(editor, "123");
  Press(editor, KeyType::kEnter);
  Type(editor, "456");
  Press(editor, KeyType::kUp);
  Press(editor, KeyType::kLeft);
  editor.HandleKey(Key::ShiftOf(KeyType::kDown));
  const Editor::View view = editor.Draw({5, 20});
  EXPECT_EQ(view.lines[0], std::string("12\x1b[7m3\x1b[27m"));
  EXPECT_EQ(view.lines[1], std::string("\x1b[7m45\x1b[27m6"));
}

TEST(Editor, TogglesBoldOnSelectionAndDrawsIt) {
  Editor editor("문서.tdoc");
  Type(editor, "123456");
  Press(editor, KeyType::kLeft, 2);
  editor.HandleKey(Key::ShiftOf(KeyType::kLeft));
  editor.HandleKey(Key::ShiftOf(KeyType::kLeft));
  editor.HandleKey(Key::Ctrl('E'));
  EXPECT_EQ(editor.Text(), std::string("12**34**56"));
  EXPECT_EQ(editor.SelectedText(), std::string("34"));  // 같은 글을 다시 선택
  EXPECT_TRUE(Contains(editor.message(), "굵게 켬"));
  // 표시는 흐리게(2), 안쪽은 굵게(1). 선택한 34는 반전(7)
  const Editor::View view = editor.Draw({5, 20});
  EXPECT_EQ(view.lines[0],
            std::string("12\x1b[2m**\x1b[7m\x1b[22m\x1b[1m34\x1b[27m"
                        "\x1b[22m\x1b[2m**\x1b[22m56"));
  editor.HandleKey(Key::Ctrl('E'));  // 다시 누르면 끔
  EXPECT_EQ(editor.Text(), std::string("123456"));
  EXPECT_EQ(editor.SelectedText(), std::string("34"));
  EXPECT_TRUE(Contains(editor.message(), "굵게 끔"));
  editor.HandleKey(Key::Ctrl('Z'));  // 한 번에 하나씩 되돌림
  EXPECT_EQ(editor.Text(), std::string("12**34**56"));
  editor.HandleKey(Key::Ctrl('Z'));
  EXPECT_EQ(editor.Text(), std::string("123456"));
}

TEST(Editor, UnderlinesWithinOneLineOnly) {
  Editor editor("문서.tdoc");
  editor.HandleKey(Key::Ctrl('U'));  // 선택이 없으면 안내만 함
  EXPECT_TRUE(Contains(editor.message(), "먼저 선택함"));
  Type(editor, "12");
  Press(editor, KeyType::kEnter);
  Type(editor, "34");
  editor.HandleKey(Key::Ctrl('A'));  // 두 줄을 선택함
  editor.HandleKey(Key::Ctrl('U'));
  EXPECT_EQ(editor.Text(), std::string("12\n34"));
  EXPECT_TRUE(Contains(editor.message(), "한 줄 안에서만"));
  Press(editor, KeyType::kEnd);
  editor.HandleKey(Key::ShiftOf(KeyType::kHome));
  editor.HandleKey(Key::Ctrl('U'));
  EXPECT_EQ(editor.Text(), std::string("12\n__34__"));
  Press(editor, KeyType::kEnd);  // 선택을 풀고 줄 끝으로
  const Editor::View view = editor.Draw({5, 20});
  EXPECT_EQ(view.lines[1],
            std::string("\x1b[2m__\x1b[22m\x1b[4m34\x1b[2m\x1b[24m__"
                        "\x1b[22m"));
}

TEST(Editor, UndoesAndRedoesEdits) {
  Editor editor("문서.tdoc");
  Type(editor, "wkddo qhrhtj");  // 장애 보고서
  editor.HandleKey(Key::Ctrl('Z'));  // 조합 중인 '서'까지 넣고 "보고서"를 되돌림
  EXPECT_EQ(editor.Text(), std::string("장애 "));
  editor.HandleKey(Key::Ctrl('Z'));
  EXPECT_EQ(editor.Text(), std::string(""));
  editor.HandleKey(Key::Ctrl('Z'));
  EXPECT_EQ(editor.message(), std::string("되돌릴 것이 없음"));
  editor.HandleKey(Key::Ctrl('Y'));
  editor.HandleKey(Key::Ctrl('Y'));
  EXPECT_EQ(editor.Text(), std::string("장애 보고서"));
  Type(editor, "1");  // 커서가 다시 실행한 글 뒤에 있음
  EXPECT_EQ(editor.Text(), std::string("장애 보고서1"));
}

TEST(Editor, UndoesCutPasteAndBackspace) {
  Editor editor("문서.tdoc");
  Type(editor, "123 456");
  editor.HandleKey(Key::ShiftOf(KeyType::kHome));
  editor.HandleKey(Key::Ctrl('X'));
  EXPECT_EQ(editor.Text(), std::string(""));
  editor.HandleKey(Key::Ctrl('Z'));
  EXPECT_EQ(editor.Text(), std::string("123 456"));
  Press(editor, KeyType::kBackspace, 3);  // 이어서 지운 세 글자는 한 단계
  EXPECT_EQ(editor.Text(), std::string("123 456"));  // 커서가 처음에 있음
  editor.HandleKey(Key::CtrlOf(KeyType::kEnd));
  Press(editor, KeyType::kBackspace, 3);
  EXPECT_EQ(editor.Text(), std::string("123 "));
  editor.HandleKey(Key::Ctrl('Z'));
  EXPECT_EQ(editor.Text(), std::string("123 456"));
  editor.HandleKey(Key::Ctrl('V'));
  editor.HandleKey(Key::Ctrl('Z'));
  EXPECT_EQ(editor.Text(), std::string("123 456"));
}

TEST(Editor, FindsNextAndPreviousWithHangulQuery) {
  Editor editor("문서.tdoc");
  Type(editor, "wkddo qhrhtj wkddo dnjsdls");  // 장애 보고서 장애 원인
  editor.HandleKey(Key::CtrlOf(KeyType::kHome));
  EXPECT_EQ(editor.Text(), std::string("장애 보고서 장애 원인"));

  editor.HandleKey(Key::Ctrl('F'));
  EXPECT_TRUE(editor.searching());
  Type(editor, "wkddo");  // 찾기 입력에서도 두벌식으로 조합함
  EXPECT_TRUE(Contains(editor.message(), "찾기: 장애"));
  EXPECT_EQ(editor.Text(), std::string("장애 보고서 장애 원인"));  // 문서는 그대로

  Press(editor, KeyType::kEnter);
  EXPECT_EQ(editor.SelectedText(), std::string("장애"));
  EXPECT_TRUE(Contains(editor.message(), "2개 중 1번째"));
  Press(editor, KeyType::kEnter);
  EXPECT_TRUE(Contains(editor.message(), "2개 중 2번째"));
  Press(editor, KeyType::kEnter);  // 끝을 지나 처음으로
  EXPECT_TRUE(Contains(editor.message(), "2개 중 1번째"));
  EXPECT_TRUE(Contains(editor.message(), "처음부터 다시 찾음"));
  Press(editor, KeyType::kUp);  // 이전: 처음보다 앞은 없으므로 끝 쪽
  EXPECT_TRUE(Contains(editor.message(), "2개 중 2번째"));
  EXPECT_TRUE(Contains(editor.message(), "끝에서부터 다시 찾음"));

  Press(editor, KeyType::kEscape);
  EXPECT_FALSE(editor.searching());
  EXPECT_EQ(editor.SelectedText(), std::string("장애"));  // 찾은 글은 선택한 채
  EXPECT_EQ(editor.Text(), std::string("장애 보고서 장애 원인"));
}

TEST(Editor, FindsAgainAndReportsMissingText) {
  Editor editor("문서.tdoc");
  editor.HandleKey(Key::Ctrl('K'));  // 영문
  Type(editor, "abc abc");
  editor.HandleKey(Key::Ctrl('G'));
  EXPECT_TRUE(Contains(editor.message(), "찾을 글이 없음"));

  editor.HandleKey(Key::Ctrl('F'));
  Type(editor, "abd");
  Press(editor, KeyType::kBackspace);  // 찾을 글에서 한 글자 지움
  Type(editor, "x");
  Press(editor, KeyType::kEnter);
  EXPECT_TRUE(Contains(editor.message(), "찾지 못함"));
  EXPECT_TRUE(Contains(editor.message(), "찾기: abx"));
  Press(editor, KeyType::kBackspace);
  Press(editor, KeyType::kBackspace);
  Type(editor, "bc");
  Press(editor, KeyType::kEnter);  // 커서가 문서 끝이라 처음부터
  EXPECT_TRUE(Contains(editor.message(), "2개 중 1번째"));
  editor.HandleKey(Key::Ctrl('F'));  // 다시 눌러도 닫힘
  EXPECT_FALSE(editor.searching());

  editor.HandleKey(Key::Ctrl('G'));  // 지난번 찾을 글로 다음 찾기
  EXPECT_TRUE(Contains(editor.message(), "2개 중 2번째"));
  EXPECT_EQ(editor.SelectedText(), std::string("abc"));
  EXPECT_EQ(editor.Text(), std::string("abc abc"));
}

TEST(Editor, ReplacesOneByOneWithHangul) {
  Editor editor("문서.tdoc");
  Type(editor, "wkddo qhrhtj wkddo dnjsdls");  // 장애 보고서 장애 원인
  editor.HandleKey(Key::CtrlOf(KeyType::kHome));

  editor.HandleKey(Key::Ctrl('R'));  // 찾을 글이 없으니 찾을 글 칸부터
  EXPECT_TRUE(editor.replacing());
  Type(editor, "wkddo");
  EXPECT_TRUE(Contains(editor.message(), "찾기: [장애] → 바꿀 글: "));
  Press(editor, KeyType::kTab);  // 조합 중인 글자를 넣고 바꿀 글 칸으로
  Type(editor, "dhfb");  // 오류
  EXPECT_TRUE(Contains(editor.message(), "찾기: 장애 → 바꿀 글: [오류]"));

  Press(editor, KeyType::kEnter);  // 처음에는 찾아서 선택만 함
  EXPECT_EQ(editor.SelectedText(), std::string("장애"));
  EXPECT_EQ(editor.Text(), std::string("장애 보고서 장애 원인"));
  Press(editor, KeyType::kEnter);  // 선택한 것을 바꾸고 다음을 선택함
  EXPECT_EQ(editor.Text(), std::string("오류 보고서 장애 원인"));
  EXPECT_TRUE(Contains(editor.message(), "바꿈 | 1개 중 1번째"));
  EXPECT_EQ(editor.SelectedText(), std::string("장애"));
  Press(editor, KeyType::kEnter);
  EXPECT_EQ(editor.Text(), std::string("오류 보고서 오류 원인"));
  EXPECT_TRUE(Contains(editor.message(), "바꿈 | 더 없음"));
  EXPECT_TRUE(editor.modified());

  Press(editor, KeyType::kEscape);
  EXPECT_FALSE(editor.searching());
  EXPECT_FALSE(editor.replacing());
  editor.HandleKey(Key::Ctrl('Z'));  // 하나씩 바꾼 것은 하나씩 되돌림
  EXPECT_EQ(editor.Text(), std::string("오류 보고서 장애 원인"));
}

TEST(Editor, ReplacesAllAndUndoesAtOnce) {
  Editor editor("문서.tdoc");
  editor.HandleKey(Key::Ctrl('K'));  // 영문
  Type(editor, "disk full\ndisk slow\nno disk");

  editor.HandleKey(Key::Ctrl('F'));
  Type(editor, "disk");
  Press(editor, KeyType::kEscape);
  editor.HandleKey(Key::Ctrl('R'));  // 찾을 글이 있으면 바꿀 글 칸부터
  EXPECT_TRUE(Contains(editor.message(), "찾기: disk → 바꿀 글: []"));
  Type(editor, "SSD");
  editor.HandleKey(Key::Ctrl('A'));
  EXPECT_EQ(editor.Text(), std::string("SSD full\nSSD slow\nno SSD"));
  EXPECT_TRUE(Contains(editor.message(), "3곳을 모두 바꿈"));
  EXPECT_TRUE(editor.searching());  // 바꾸기 입력은 열린 채

  editor.HandleKey(Key::Ctrl('A'));  // 더 바꿀 것이 없음
  EXPECT_TRUE(Contains(editor.message(), "찾지 못함"));
  editor.HandleKey(Key::Ctrl('R'));  // 다시 누르면 닫힘
  EXPECT_FALSE(editor.searching());
  editor.HandleKey(Key::Ctrl('Z'));
  EXPECT_EQ(editor.Text(), std::string("disk full\ndisk slow\nno disk"));
}

namespace {

// 지난 보고서 2개와 편집할 문서가 있는 폴더
std::string MakeReportFolder() {
  const std::filesystem::path folder =
      std::filesystem::temp_directory_path() / "terdoc_editor_reports";
  std::filesystem::remove_all(folder);
  std::filesystem::create_directories(folder);
  std::string error;
  terdoc::SaveDocument((folder / "disk.tdoc").u8string(),
                       U"증상\n디스크가 꽉 차서 로그를 쓰지 못함\n\n"
                       U"조치\n지난 로그를 압축함",
                       error);
  terdoc::SaveDocument((folder / "cert.tdoc").u8string(),
                       U"인증서가 만료되어 로그인이 안 됨", error);
  return folder.u8string();
}

}  // namespace

TEST(Editor, CtrlLShowsSimilarRecordsAndQuotesOne) {
  const std::string folder = MakeReportFolder();
  Editor editor(folder + "/지금.tdoc");
  Type(editor, "디스크가 꽉 참");
  editor.HandleKey(Key::Ctrl('L'));
  EXPECT_TRUE(editor.similar_open());
  EXPECT_EQ(editor.similar().size(), std::size_t{1});
  if (editor.similar().empty()) return;
  EXPECT_EQ(editor.similar()[0].source, std::string("disk.tdoc"));

  const Editor::View view = editor.Draw({10, 60});
  EXPECT_EQ(view.lines.size(), std::size_t{10});
  EXPECT_TRUE(Contains(view.lines[6], "비슷한 지난 기록"));
  EXPECT_TRUE(Contains(view.lines[7], "1. disk.tdoc 1번 문단"));
  EXPECT_TRUE(Contains(view.lines[8], "디스크가 꽉 차서"));

  Press(editor, KeyType::kEnter);  // 고른 기록을 인용해 넣음
  EXPECT_FALSE(editor.similar_open());
  EXPECT_EQ(editor.Text(),
            std::string("디스크가 꽉 참\n\n> 증상\n> 디스크가 꽉 차서 로그를 "
                        "쓰지 못함\n> (출처: disk.tdoc 1번 문단)"));
  editor.HandleKey(Key::Ctrl('Z'));  // 인용은 한 번에 되돌림
  EXPECT_EQ(editor.Text(), std::string("디스크가 꽉 참"));
  std::filesystem::remove_all(std::filesystem::u8path(folder));
}

TEST(Editor, CtrlNInsertsActionDraftWithSource) {
  const std::string folder = MakeReportFolder();
  Editor editor(folder + "/지금.tdoc");
  editor.HandleKey(Key::Ctrl('N'));  // 증상이 없으면 창을 열지 않음
  EXPECT_FALSE(editor.draft_open());
  EXPECT_TRUE(Contains(editor.message(), "증상이 없음"));

  Type(editor, "증상\n디스크가 꽉 참\n\n조치\n");
  editor.HandleKey(Key::Ctrl('N'));
  EXPECT_TRUE(editor.draft_open());
  EXPECT_EQ(editor.draft().sentences.size(), std::size_t{1});
  if (editor.draft().sentences.empty()) return;
  EXPECT_EQ(editor.draft().query, std::string("디스크가 꽉 참"));
  const Editor::View view = editor.Draw({10, 60});
  EXPECT_TRUE(Contains(view.lines[6], "조치 초안 (질의: 디스크가 꽉 참)"));
  EXPECT_TRUE(Contains(view.lines[7], "1. 지난 로그를 압축함"));
  EXPECT_TRUE(
      Contains(view.lines[8], "(출처: disk.tdoc 2번 문단, 버전 없음)  관련 1.00"));

  Press(editor, KeyType::kEnter);  // 조치 칸의 빈 줄에 넣음
  EXPECT_FALSE(editor.draft_open());
  EXPECT_EQ(editor.Text(),
            std::string("증상\n디스크가 꽉 참\n\n조치\n지난 로그를 압축함 "
                        "(출처: disk.tdoc 2번 문단, 버전 없음)"));
  editor.HandleKey(Key::Ctrl('N'));  // 이미 넣은 문장은 다시 고르지 않음
  EXPECT_FALSE(editor.draft_open());
  editor.HandleKey(Key::Ctrl('Z'));  // 넣은 문장은 한 번에 되돌림
  EXPECT_EQ(editor.Text(), std::string("증상\n디스크가 꽉 참\n\n조치\n"));
  std::filesystem::remove_all(std::filesystem::u8path(folder));
}

TEST(Editor, CtrlLNeedsParagraphAndClosesOnOtherKeys) {
  const std::string folder = MakeReportFolder();
  Editor editor(folder + "/지금.tdoc");
  editor.HandleKey(Key::Ctrl('L'));
  EXPECT_FALSE(editor.similar_open());
  EXPECT_TRUE(Contains(editor.message(), "문단이 비어 있음"));

  Type(editor, "인증서 만료");
  editor.HandleKey(Key::Ctrl('L'));
  EXPECT_TRUE(editor.similar_open());
  Type(editor, "!");  // 창에서 쓰지 않는 키는 창을 닫고 그대로 입력됨
  EXPECT_FALSE(editor.similar_open());
  EXPECT_EQ(editor.Text(), std::string("인증서 만료!"));

  editor.set_reports_folder(folder + "/없는폴더");
  editor.HandleKey(Key::Ctrl('L'));
  EXPECT_FALSE(editor.similar_open());
  EXPECT_TRUE(Contains(editor.message(), "폴더를 열 수 없음"));
  std::filesystem::remove_all(std::filesystem::u8path(folder));
}

TEST(Editor, StatusBarShowsDocumentType) {
  terdoc::MlpOptions options;
  options.buckets = 128;
  options.hidden = 16;
  options.epochs = 60;
  options.batch_size = 3;
  options.learning_rate = 0.01;
  terdoc::MlpClassifier mlp(options);
  mlp.Train({{"디스크 용량 부족", 0},
             {"디스크가 가득 참", 0},
             {"로그로 디스크 공간 없음", 0},
             {"메모리 누수 발생", 1},
             {"메모리 부족으로 종료", 1},
             {"힙 메모리 증가", 1}},
            2);
  const std::string model = TempPath("terdoc_editor_model.bin");
  std::string error;
  EXPECT_TRUE(mlp.Save(model, {"디스크", "메모리"}, error));

  Editor editor("문서.tdoc");
  editor.set_model_path(model);
  EXPECT_EQ(editor.TypeLabel(), std::string(""));  // 빈 문서는 보여 주지 않음
  Type(editor, "디스크 공간 부족");
  EXPECT_TRUE(Contains(editor.TypeLabel(), "유형 디스크"));
  const Editor::View view = editor.Draw({5, 80});
  EXPECT_TRUE(Contains(view.lines.back(), "[유형 디스크"));
  // 화면이 좁으면 유형은 빼고 안내와 줄·칸을 보여 줌
  EXPECT_FALSE(Contains(editor.Draw({5, 40}).lines.back(), "유형"));

  std::ofstream(std::filesystem::u8path(model)) << "모델 아님";
  Editor broken("문서.tdoc");
  broken.set_model_path(model);
  Type(broken, "디스크");
  EXPECT_EQ(broken.TypeLabel(), std::string(""));
  EXPECT_TRUE(Contains(broken.message(), "모델 파일이 아님"));
  std::filesystem::remove(std::filesystem::u8path(model));

  Editor no_model("문서.tdoc");
  no_model.set_model_path(model);  // 파일이 없으면 알리지 않음
  Type(no_model, "디스크");
  EXPECT_EQ(no_model.TypeLabel(), std::string(""));
  EXPECT_FALSE(Contains(no_model.message(), "모델"));
}

TEST(Editor, CtrlTInsertsReportFormAndUndoesAtOnce) {
  Editor editor("문서.tdoc");
  editor.set_report_source("2026-12-09 20:26", "web-03");
  editor.HandleKey(Key::Ctrl('T'));
  EXPECT_TRUE(Contains(editor.Text(), "일시: 2026-12-09 20:26 ~ \n"));
  EXPECT_TRUE(Contains(editor.Text(), "장비: web-03\n유형: \n"));
  EXPECT_TRUE(Contains(editor.Text(), "\n재발 방지\n"));
  EXPECT_TRUE(editor.modified());
  Type(editor, "fhrm");  // 커서는 "제목: " 뒤
  EXPECT_EQ(editor.Text().substr(0, 14), std::string("제목: 로그"));
  editor.HandleKey(Key::Ctrl('Z'));  // 제목 입력 되돌리기
  editor.HandleKey(Key::Ctrl('Z'));  // 양식 전체를 한 번에 되돌림
  EXPECT_EQ(editor.Text(), std::string(""));
}

TEST(Editor, CtrlTPutsHeaderAboveTextAndFillsType) {
  terdoc::MlpOptions options;
  options.buckets = 128;
  options.hidden = 16;
  options.epochs = 60;
  options.batch_size = 3;
  options.learning_rate = 0.01;
  terdoc::MlpClassifier mlp(options);
  mlp.Train({{"디스크 용량 부족", 0},
             {"디스크가 가득 참", 0},
             {"로그로 디스크 공간 없음", 0},
             {"메모리 누수 발생", 1},
             {"메모리 부족으로 종료", 1},
             {"힙 메모리 증가", 1}},
            2);
  const std::string model = TempPath("terdoc_editor_form_model.bin");
  std::string error;
  EXPECT_TRUE(mlp.Save(model, {"디스크", "메모리"}, error));

  Editor editor("문서.tdoc");
  editor.set_model_path(model);
  editor.set_report_source("2026-12-09 20:26", "db-01");
  Type(editor, "eltmzm rhdrks qnwhr");
  EXPECT_EQ(editor.Text(), std::string("디스크 공간 부족"));
  editor.HandleKey(Key::Ctrl('T'));
  const std::string text = editor.Text();
  EXPECT_TRUE(Contains(text, "장비: db-01\n유형: 디스크\n영향: \n\n"
                             "디스크 공간 부족"));
  EXPECT_FALSE(Contains(text, "재발 방지"));  // 글이 있으면 머리만 넣음

  // 양식이 이미 있으면 유형 칸만 지금 문서로 다시 채움
  Press(editor, KeyType::kEnd);
  editor.HandleKey(Key::CtrlOf(KeyType::kEnd));
  Type(editor, " ");
  editor.HandleKey(Key::Ctrl('T'));
  EXPECT_TRUE(Contains(editor.message(), "유형 칸을 채움"));
  EXPECT_EQ(editor.Text().find("유형:"), editor.Text().rfind("유형:"));
  editor.HandleKey(Key::Ctrl('Z'));
  EXPECT_TRUE(Contains(editor.Text(), "유형: 디스크\n"));
  std::filesystem::remove(std::filesystem::u8path(model));

  // 모델이 없으면 양식은 넣되 유형 칸은 비우고, 다시 누르면 알림
  Editor no_model("문서.tdoc");
  no_model.set_report_source("2026-12-09 20:26", "db-01");
  Type(no_model, "eltmzm");
  no_model.HandleKey(Key::Ctrl('T'));
  EXPECT_TRUE(Contains(no_model.Text(), "유형: \n"));
  no_model.HandleKey(Key::Ctrl('T'));
  EXPECT_TRUE(Contains(no_model.message(), "유형을 정할 모델이 없음"));
}

TEST(Editor, CtrlDCyclesParagraphAlign) {
  Editor editor("문서.tdoc");
  Type(editor, "wpahr");  // 제목
  Press(editor, KeyType::kEnter);
  Type(editor, "qhs");  // 본
  Press(editor, KeyType::kUp);
  editor.HandleKey(Key::Ctrl('D'));
  EXPECT_EQ(editor.Text(), std::string("->제목<-\n본"));
  EXPECT_TRUE(Contains(editor.message(), "정렬: 가운데"));
  // 폭 20에서 "->제목<-"는 8칸이라 앞에 6칸을 비움. 표시는 흐리게
  Editor::View view = editor.Draw({5, 20});
  EXPECT_EQ(view.lines[0], std::string("      \x1b[2m->\x1b[22m제목"
                                       "\x1b[2m<-\x1b[22m"));
  EXPECT_EQ(view.lines[1], std::string("본"));  // 다음 문단은 그대로
  // 위로 올라와 커서는 '제' 뒤: 6 + "->" 2칸 + '제' 2칸 다음
  EXPECT_EQ(view.cursor_col, 11);
  editor.HandleKey(Key::Ctrl('D'));
  EXPECT_EQ(editor.Text(), std::string("->제목->\n본"));
  view = editor.Draw({5, 20});
  EXPECT_EQ(view.lines[0].substr(0, 13), std::string("            \x1b"));
  editor.HandleKey(Key::Ctrl('D'));
  EXPECT_EQ(editor.Text(), std::string("제목\n본"));
  EXPECT_TRUE(Contains(editor.message(), "정렬: 왼쪽"));
  Type(editor, "1");  // 커서가 본문 안에 남아 있음
  EXPECT_EQ(editor.Text(), std::string("제1목\n본"));
  editor.HandleKey(Key::Ctrl('Z'));
  editor.HandleKey(Key::Ctrl('Z'));  // 정렬 바꾸기는 한 번에 하나씩 되돌림
  EXPECT_EQ(editor.Text(), std::string("->제목->\n본"));
}

TEST(Editor, CentersEachWrappedRowOfParagraph) {
  Editor editor("문서.tdoc");
  Type(editor, "가나다라마바");  // 12칸, 폭 10이면 두 화면 줄
  editor.HandleKey(Key::Ctrl('D'));
  // "->가나다라" 10칸, "마바<-" 6칸이라 둘째 줄만 2칸 비움
  const Editor::View view = editor.Draw({5, 10});
  EXPECT_EQ(view.lines[0].substr(0, 4), std::string("\x1b[2m"));
  EXPECT_EQ(view.lines[1].substr(0, 8), std::string("  마바"));
}

TEST(Editor, CtrlPInsertsPageBreakLine) {
  Editor editor("문서.tdoc");
  editor.HandleKey(Key::Ctrl('K'));
  Type(editor, "ab");
  Press(editor, KeyType::kLeft);
  editor.HandleKey(Key::Ctrl('P'));  // 줄 가운데: 나눔 줄을 따로 둠
  EXPECT_EQ(editor.Text(), std::string("a\n--- 쪽 나눔 ---\nb"));
  EXPECT_TRUE(Contains(editor.message(), "(2/2쪽)"));
  // 나눔 줄은 흐리게, 남은 폭(20 - 15칸)은 빈칸 하나와 흐린 선으로 채움
  const Editor::View view = editor.Draw({6, 20});
  EXPECT_EQ(view.lines[1], std::string("\x1b[2m--- 쪽 나눔 ---\x1b[22m"
                                       " \x1b[2m----\x1b[22m"));
  EXPECT_EQ(view.cursor_row, 3);  // 커서는 다음 쪽 처음
  EXPECT_EQ(view.cursor_col, 1);
  editor.HandleKey(Key::Ctrl('Z'));  // 한 번에 되돌림
  EXPECT_EQ(editor.Text(), std::string("ab"));
  Press(editor, KeyType::kHome);
  editor.HandleKey(Key::Ctrl('P'));  // 줄 처음: 앞에 줄바꿈을 더하지 않음
  EXPECT_EQ(editor.Text(), std::string("--- 쪽 나눔 ---\nab"));
  // 좁은 화면에서 나눔 줄이 나뉘면 선을 덧붙이지 않음
  EXPECT_EQ(editor.Draw({6, 10}).lines[0],
            std::string("\x1b[2m--- 쪽 나\x1b[22m"));
}

TEST(Editor, StatusBarShowsPageAndCharCounts) {
  Editor editor("문서.tdoc");
  editor.HandleKey(Key::Ctrl('K'));
  Type(editor, "ab c");
  Press(editor, KeyType::kLeft, 2);
  editor.HandleKey(Key::Ctrl('P'));  // "ab\n--- 쪽 나눔 ---\n c"
  EXPECT_TRUE(Contains(editor.Draw({5, 80}).lines.back(), "2/2쪽 4자"));
  Press(editor, KeyType::kUp, 2);  // 첫 쪽으로 가면 쪽 번호가 바뀜
  EXPECT_TRUE(Contains(editor.Draw({5, 80}).lines.back(), "1/2쪽 4자"));
  // 화면이 좁으면 쪽·글자 수는 빼고 줄·칸을 보여 줌
  const std::string narrow = editor.Draw({5, 60}).lines.back();
  EXPECT_FALSE(Contains(narrow, "쪽 "));
  EXPECT_TRUE(Contains(narrow, "1줄"));
}

TEST(Editor, CtrlSKeepsVersionsAndCtrlORestoresOne) {
  const std::string path = FreshDocument("terdoc_editor_versions.tdoc");
  {
    Editor editor(path);
    std::string error;
    EXPECT_TRUE(editor.Open(error));
    editor.set_report_source("2026-12-13 14:15", "web-01");
    editor.HandleKey(Key::Ctrl('O'));  // 아직 남긴 버전이 없음
    EXPECT_FALSE(editor.versions_open());
    EXPECT_TRUE(Contains(editor.message(), "남긴 버전이 없음"));

    Type(editor, "wkddo");
    editor.HandleKey(Key::Ctrl('S'));
    EXPECT_TRUE(Contains(editor.message(), "1번 버전"));
    editor.HandleKey(Key::Ctrl('S'));  // 바뀐 것이 없으면 새로 남기지 않음
    EXPECT_FALSE(Contains(editor.message(), "번 버전"));
    editor.set_report_source("2026-12-13 14:20", "web-01");
    Type(editor, " qhrhtj");
    editor.HandleKey(Key::Ctrl('S'));
    EXPECT_TRUE(Contains(editor.message(), "2번 버전"));

    // 버전 창은 새 버전부터 보여 줌
    editor.HandleKey(Key::Ctrl('O'));
    EXPECT_TRUE(editor.versions_open());
    EXPECT_EQ(editor.versions().size(), std::size_t{2});
    EXPECT_EQ(editor.versions()[0].number, 2);
    const Editor::View view = editor.Draw({8, 60});
    EXPECT_TRUE(Contains(view.lines[5], "2번  2026-12-13 14:20  6자"));
    EXPECT_TRUE(Contains(view.lines[6], "1번  2026-12-13 14:15  2자"));
    Press(editor, KeyType::kDown);
    EXPECT_EQ(editor.version_selected(), std::size_t{1});
    Press(editor, KeyType::kEnter);  // 1번 버전으로 되돌림
    EXPECT_FALSE(editor.versions_open());
    EXPECT_EQ(editor.Text(), std::string("장애"));
    EXPECT_TRUE(editor.modified());
    EXPECT_TRUE(Contains(editor.message(), "1번 버전(2026-12-13 14:15)"));
    editor.HandleKey(Key::Ctrl('Z'));  // 한 번에 되돌리기 전으로
    EXPECT_EQ(editor.Text(), std::string("장애 보고서"));

    // 다른 키를 누르면 창을 닫고 그 키를 처리함
    editor.HandleKey(Key::Ctrl('O'));
    Press(editor, KeyType::kEnd);
    EXPECT_FALSE(editor.versions_open());
    Type(editor, "!");
    EXPECT_EQ(editor.Text(), std::string("장애 보고서!"));
    EXPECT_TRUE(editor.HandleKey(Key::Ctrl('Q')));  // 저장 안 함: 한 번 더
    EXPECT_FALSE(editor.HandleKey(Key::Ctrl('Q')));
  }
  {
    // 버전 파일이 바뀌었으면 되돌리지 않음
    std::ofstream(std::filesystem::u8path(
                      terdoc::VersionStore(path).VersionPath(1)),
                  std::ios::binary | std::ios::trunc)
        << "TERDOC 1\n바뀐 글";
    Editor editor(path);
    std::string error;
    EXPECT_TRUE(editor.Open(error));
    editor.HandleKey(Key::Ctrl('O'));
    // 창을 열 때 검사해 바뀐 버전을 표시함
    EXPECT_TRUE(Contains(editor.message(), "1번 버전부터 맞지 않음"));
    EXPECT_EQ(editor.version_states().size(), std::size_t{2});
    EXPECT_TRUE(editor.version_states()[0] == terdoc::VersionState::kOk);
    EXPECT_TRUE(editor.version_states()[1] ==
                terdoc::VersionState::kFileChanged);
    const Editor::View view = editor.Draw({8, 70});
    EXPECT_FALSE(Contains(view.lines[5], "[파일"));
    EXPECT_TRUE(Contains(view.lines[6], "[파일이 바뀜]"));
    Press(editor, KeyType::kDown);
    Press(editor, KeyType::kEnter);
    EXPECT_EQ(editor.Text(), std::string("장애 보고서"));
    EXPECT_TRUE(Contains(editor.message(), "해시가 목록과 다름"));
    EXPECT_FALSE(editor.HandleKey(Key::Ctrl('Q')));
  }
  std::filesystem::remove(std::filesystem::u8path(path));
  std::filesystem::remove(std::filesystem::u8path(path + ".journal"));
  RemoveVersions(path);
}

TEST(Editor, InsertsLogSummaryRecord) {
  const std::string log = TempPath("terdoc_editor_summary.log");
  {
    std::ofstream out(std::filesystem::u8path(log), std::ios::binary);
    for (int i = 0; i < 10; ++i) out << "01:0" << i << " GET /api 200\n";
    for (int i = 0; i < 10; ++i) {
      out << "01:1" << i << " write() failed (28: No space left on device)\n";
    }
  }
  Editor editor("문서.tdoc");
  editor.set_report_source("2026-12-18 02:14", "web-03");
  editor.HandleKey(Key::Ctrl('W'));
  Type(editor, "#" + log + " 1-20");
  Press(editor, KeyType::kEnter);
  EXPECT_FALSE(editor.recording());
  const std::string text = editor.Text();
  EXPECT_TRUE(Contains(text, "[로그 요약] 2026-12-18 02:14 | "));
  EXPECT_TRUE(Contains(text, " 1-20줄 | 묶음 2개 | 해시 "));
  EXPECT_TRUE(
      Contains(text, "\n| 새로 나옴 | 10건 | 11줄부터 | write() failed"));
  EXPECT_TRUE(terdoc::CheckRecords(text)[0].ok);
  EXPECT_TRUE(Contains(editor.message(), "로그 요약을 넣음 (4줄)"));
  editor.HandleKey(Key::Ctrl('Z'));
  EXPECT_EQ(editor.Text(), std::string(""));
  std::filesystem::remove(std::filesystem::u8path(log));
}

TEST(Editor, InsertsCommandRecordAtCursor) {
  Editor editor("문서.tdoc");
  editor.set_report_source("2026-12-15 22:50", "web-03");
  Type(editor, "증상");
  editor.HandleKey(Key::Ctrl('W'));
  EXPECT_TRUE(editor.recording());
  // 한글 모드여도 명령은 누른 글자 그대로 받음
  Type(editor, "echo hellp");
  Press(editor, KeyType::kBackspace);
  Type(editor, "o");
  EXPECT_TRUE(Contains(editor.message(), "명령 기록: echo hello"));
  Press(editor, KeyType::kEnter);
  EXPECT_FALSE(editor.recording());
  const std::string text = editor.Text();
  // 줄 중간이면 다음 줄부터 넣음
  EXPECT_TRUE(Contains(text, "증상\n[명령 기록] 2026-12-15 22:50 | "
                             "echo hello | 종료 0 | 1줄 | 해시 "));
  EXPECT_TRUE(Contains(text, "\n| hello\n[기록 끝]\n"));
  EXPECT_EQ(terdoc::CheckRecords(text).size(), std::size_t{1});
  EXPECT_TRUE(terdoc::CheckRecords(text)[0].ok);
  EXPECT_TRUE(Contains(editor.message(), "기록을 넣음 (4줄)"));

  // 한 번의 되돌리기로 기록 전체가 빠짐
  editor.HandleKey(Key::Ctrl('Z'));
  EXPECT_EQ(editor.Text(), std::string("증상"));

  // 잘못된 입력은 알리고 입력 칸을 그대로 둠, Esc로 취소
  editor.HandleKey(Key::Ctrl('W'));
  Type(editor, "@app.log");
  Press(editor, KeyType::kEnter);
  EXPECT_TRUE(editor.recording());
  EXPECT_TRUE(Contains(editor.message(), "줄 범위가 없음"));
  Press(editor, KeyType::kEscape);
  EXPECT_FALSE(editor.recording());
  EXPECT_EQ(editor.Text(), std::string("증상"));
}
