// 장애 보고서 양식.
// 편집기에서 Ctrl+T를 누르면 넣는 보고서 머리(제목, 일시, 장비, 유형, 영향)와
// 본문 칸(증상, 원인, 조치, 재발 방지)을 만듦. 일시는 지금 시각, 장비는 이
// 컴퓨터 이름, 유형은 상태 표시줄 분류(가장 높은 확률이 0.5 미만이면 후보
// 2개)로 미리 채움. 형식은 Sources/data/reports의 예시 보고서와 같음.

#ifndef TERDOC_EDIT_REPORT_TEMPLATE_H_
#define TERDOC_EDIT_REPORT_TEMPLATE_H_

#include <cstddef>
#include <ctime>
#include <string>

#include "ai/type_guesser.h"

namespace terdoc {

struct ReportFields {
  std::string time;  // 일시 칸의 시작 시각 (예: "2026-12-09 20:26")
  std::string host;  // 장비 칸 (예: "web-03"). 모르면 빈 문자열
  std::string type;  // 유형 칸 (예: "디스크"). 모르면 빈 문자열
};

// 시각을 "YYYY-MM-DD HH:MM"으로 만듦
std::string FormatReportTime(const std::tm& time);
// 지금 지역 시각을 "YYYY-MM-DD HH:MM"으로 만듦
std::string CurrentReportTime();
// 이 컴퓨터 이름. 도메인(첫 '.' 뒤)은 뺌. 알 수 없으면 빈 문자열
std::string HostName();
// 분류 결과를 유형 칸 글로 만듦. 정했으면 "디스크",
// 정하지 못했으면 "미정(후보 네트워크·메모리)", 결과가 없으면 ""
std::string ReportTypeValue(const TypeGuess& guess);

// 보고서 머리 다섯 줄과 그 뒤 빈 줄
std::string ReportHeader(const ReportFields& fields);
// 보고서 머리와 본문 칸 네 개 (빈 문서에 넣는 전체 양식)
std::string ReportTemplate(const ReportFields& fields);

// 첫 문단(보고서 머리)에서 "name:"으로 시작하는 줄을 찾아 그 값의 범위
// [begin, end)를 돌려줌. 값 앞의 공백 한 칸은 범위에 넣지 않음. 없으면 false
bool FindHeaderField(const std::u32string& text, const std::u32string& name,
                     std::size_t& begin, std::size_t& end);

}  // namespace terdoc

#endif  // TERDOC_EDIT_REPORT_TEMPLATE_H_
