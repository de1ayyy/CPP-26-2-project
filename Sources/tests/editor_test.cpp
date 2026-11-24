// 편집 화면의 키 처리와 화면 그리기를 확인함.

#include <filesystem>
#include <string>

#include "edit/editor.h"
#include "file/document_file.h"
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
  {
    Editor editor(path);
    std::string error;
    EXPECT_TRUE(editor.Open(error));  // 없는 파일은 새 문서로 시작
    Type(editor, "wkddo qhrhtj");
    editor.HandleKey(Key::Ctrl('S'));
    EXPECT_FALSE(editor.modified());
    EXPECT_TRUE(Contains(editor.message(), "저장함"));
  }
  Editor reopened(path);
  std::string error;
  EXPECT_TRUE(reopened.Open(error));
  EXPECT_EQ(reopened.Text(), std::string("장애 보고서"));
  std::filesystem::remove(std::filesystem::u8path(path));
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
