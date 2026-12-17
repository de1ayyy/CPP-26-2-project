// 명령줄에서 AI 도우미 기능(비슷한 장애 찾기, 장애 유형 분류, 로그 요약,
// 조치 초안)을
// 실행함.
// main.cpp가 옵션 뒤의 인자를 넘겨 부르고, 결과는 out에, 오류는 err에 씀.
// 출력 스트림을 인자로 받아 테스트에서도 결과를 확인할 수 있음.

#ifndef TERDOC_AI_AI_COMMANDS_H_
#define TERDOC_AI_AI_COMMANDS_H_

#include <iosfwd>
#include <string>
#include <vector>

namespace terdoc {

// terdoc --search <폴더> <질의> [bm25|tfidf|tf]
// 폴더의 보고서에서 질의와 비슷한 문단을 파일마다 하나씩, 3개까지 보여 줌.
// 질의가 초성(ㄷㅅㅋ)이면 초성 검색을 함.
int RunSearchCommand(const std::vector<std::string>& args, std::ostream& out,
                     std::ostream& err);

// terdoc --search-eval <폴더> <질의 파일>
// 질의마다 정답 파일의 순위를 TF·TF-IDF·BM25로 비교하고 P@1, Recall@3, MRR을 냄.
int RunSearchEvalCommand(const std::vector<std::string>& args,
                         std::ostream& out, std::ostream& err);

// terdoc --train <학습 파일> <평가 파일> <모델 파일>
// DNN을 학습해 저장하고, 평가 데이터로 나이브 베이즈와 정확도를 비교함.
int RunTrainCommand(const std::vector<std::string>& args, std::ostream& out,
                    std::ostream& err);

// terdoc --train-eval <학습 파일> <평가 파일>
// 학습 데이터의 1/5을 검증용으로 떼어 DNN의 에폭 수와 가중치 감쇠를 고르고,
// 고른 설정을 평가 데이터와 5겹 교차 검증으로 나이브 베이즈와 비교함.
int RunTrainEvalCommand(const std::vector<std::string>& args,
                        std::ostream& out, std::ostream& err);

// terdoc --classify <모델 파일> <문장>
// 문장의 장애 유형별 확률을 보여 줌.
int RunClassifyCommand(const std::vector<std::string>& args,
                       std::ostream& out, std::ostream& err);

// terdoc --logs <로그 파일> [시작-끝]
// 로그 구간을 Drain으로 묶어 새로 나온 묶음, 급증, 오류를 [로그 요약] 기록으로
// 출력함.
int RunLogSummaryCommand(const std::vector<std::string>& args,
                         std::ostream& out, std::ostream& err);

// terdoc --log-eval <정답 표.csv>... [--st 기준]
// Loghub 정답 표로 Drain과 단순 묶기(숫자만 가림)의 묶음 정확도를 비교함.
int RunLogEvalCommand(const std::vector<std::string>& args, std::ostream& out,
                      std::ostream& err);

// terdoc --draft <폴더> <문서> [모델 파일]
// 문서의 증상, 로그 요약, 유형(모델이 있으면)으로 지난 보고서의 조치 문장을
// 골라 출처와 검증 상태와 함께 보여 줌.
int RunDraftCommand(const std::vector<std::string>& args, std::ostream& out,
                    std::ostream& err);

// terdoc --draft-eval <폴더> <질의 파일>
// 조치 초안을 점수 순과 MMR로 골라 Hit@3과 문장끼리 비슷한 정도를 비교하고,
// 보고서 사본을 일부러 고쳐 바뀐 근거를 검증됨으로 내지 않는지 셈.
int RunDraftEvalCommand(const std::vector<std::string>& args,
                        std::ostream& out, std::ostream& err);

}  // namespace terdoc

#endif  // TERDOC_AI_AI_COMMANDS_H_
