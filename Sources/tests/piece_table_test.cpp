// piece table 텍스트 버퍼를 확인함.

#include <string>
#include <vector>

#include "edit/piece_table.h"
#include "test_runner.h"
#include "text/utf8.h"

using terdoc::PieceTable;

namespace {

std::string Text(const PieceTable& table) {
  std::string text;
  for (char32_t ch : table.Text()) terdoc::AppendUtf8(ch, text);
  return text;
}

}  // namespace

TEST(PieceTable, StartsWithOriginalText) {
  PieceTable empty;
  EXPECT_EQ(Text(empty), std::string(""));
  EXPECT_EQ(empty.Length(), 0u);
  PieceTable table(U"장애 보고서");
  EXPECT_EQ(Text(table), std::string("장애 보고서"));
  EXPECT_EQ(table.Length(), 6u);
}

TEST(PieceTable, InsertsAtStartMiddleAndEnd) {
  PieceTable table(U"서버 장애");
  table.Insert(0, U"[긴급] ");
  table.Insert(table.Length(), U" 보고");
  table.Insert(8, U"웹 ");
  EXPECT_EQ(Text(table), std::string("[긴급] 서버 웹 장애 보고"));
  EXPECT_EQ(table.Length(), 15u);
}

TEST(PieceTable, ContinuousTypingExtendsOnePiece) {
  PieceTable table(U"ac");
  table.Insert(1, U"b");
  const std::size_t pieces = table.PieceCount();
  table.Insert(2, U"b");
  table.Insert(3, U"b");
  EXPECT_EQ(Text(table), std::string("abbbc"));
  EXPECT_EQ(table.PieceCount(), pieces);  // 이어서 친 글자는 조각을 늘리지 않음
}

TEST(PieceTable, ErasesAcrossPieces) {
  PieceTable table(U"가나다라");
  table.Insert(2, U"XYZ");
  EXPECT_EQ(Text(table), std::string("가나XYZ다라"));
  table.Erase(1, 5);  // 나, X, Y, Z, 다
  EXPECT_EQ(Text(table), std::string("가라"));
  EXPECT_EQ(table.Length(), 2u);
}

TEST(PieceTable, IgnoresOutOfRangeErase) {
  PieceTable table(U"abc");
  table.Erase(3, 1);
  table.Erase(1, 0);
  EXPECT_EQ(Text(table), std::string("abc"));
  table.Erase(1, 100);  // 끝을 넘는 범위는 끝까지만 지움
  EXPECT_EQ(Text(table), std::string("a"));
}

TEST(PieceTable, KeepsWorkingAfterManyEdits) {
  PieceTable table;
  for (int i = 0; i < 100; ++i) {
    table.Insert(0, U"한");
    table.Insert(table.Length(), U"a");
  }
  // 한글 100자 + a 100자에서 가운데 100자(한글 50자, a 50자)를 지움
  table.Erase(50, 100);
  std::string expected;
  for (int i = 0; i < 50; ++i) expected += "한";
  expected += std::string(50, 'a');
  EXPECT_EQ(table.Length(), 100u);
  EXPECT_EQ(Text(table), expected);
}

TEST(PieceTable, RecordsChangesOnlyWhenAsked) {
  PieceTable table(U"보고서");
  table.Insert(0, U"장애 ");
  EXPECT_TRUE(table.TakeChanges().empty());  // 기본은 모으지 않음

  table.set_record_changes(true);
  table.Insert(99, U"!");  // 길이보다 큰 위치는 끝으로 맞춘 위치를 적음
  table.Erase(1, 100);     // 실제로 지운 글자 수를 적음
  const std::vector<terdoc::BufferChange> changes = table.TakeChanges();
  EXPECT_EQ(changes.size(), std::size_t{2});
  EXPECT_TRUE(changes[0].insert);
  EXPECT_EQ(changes[0].position, std::size_t{6});
  EXPECT_TRUE(changes[0].text == std::u32string(U"!"));
  EXPECT_FALSE(changes[1].insert);
  EXPECT_EQ(changes[1].position, std::size_t{1});
  EXPECT_EQ(changes[1].count, std::size_t{6});
  EXPECT_TRUE(table.TakeChanges().empty());  // 꺼내면 비워짐
}

TEST(PieceTable, TextWithSpareKeepsSameText) {
  PieceTable table(U"장애 보고서");
  table.Insert(3, U"새 ");
  const std::u32string text = table.Text(1);
  EXPECT_TRUE(text == U"장애 새 보고서");
  EXPECT_TRUE(text.capacity() >= text.size() + 1);
}
