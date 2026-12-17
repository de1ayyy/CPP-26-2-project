# 터독터독 (ter.doc)

GUI와 네트워크가 없는 서버 콘솔에서 장애 보고서를 쓰는 터미널 워드프로세서입니다.
C++17 표준 라이브러리와 운영체제 API만 쓰며, 외부 라이브러리 없이 macOS, Linux, Windows에서 동작합니다.

- 한글 두벌식 입력기를 프로그램 안에 넣어, 운영체제 한글 입력기가 없는 콘솔에서도 한글을 씁니다.
- 키를 누를 때마다 입력 기록을 디스크에 내려, 강제 종료된 뒤 다시 열면 쓰던 내용을 복구합니다.
- 오프라인 AI 도우미: 지난 장애 보고서에서 비슷한 사례를 찾고(BM25 검색), 문장의 장애 유형을 분류합니다(직접 학습한 DNN).
  두 기능 모두 C++로 직접 구현했고, 네트워크와 GPU 없이 실행 파일 하나로 동작합니다.

C++프로그래밍 및 실습 개인 프로젝트 (243135 윤지연). 보고서는 [Reports](Reports) 폴더에 있습니다.

## 중간 구현물 2 (2026-12-06) 상태

| 기능 | 내용 | 상태 |
|---|---|---|
| 터미널 | macOS·Linux(termios)와 Windows 콘솔 입출력, 한글 폭 계산, 바뀐 줄만 다시 그리기 | 완료 |
| 입력기 | 두벌식 조합, 겹모음·겹받침, 받침 이동, 자모 단위 지우기, 한/영 전환 | 완료 |
| 편집 | piece table 버퍼, 커서 이동, 블록 선택·복사·잘라내기·붙여넣기, 되돌리기·다시 실행 | 완료 |
| 저장 | .tdoc 저장·열기, 입력 기록과 강제 종료 후 복구 | 완료 |
| 보고서 도구 | 찾기(다음·이전), 바꾸기·모두 바꾸기 | 완료 |
| AI 도우미 | 비슷한 장애 찾기(음절 2-gram, BM25, 초성), 장애 유형 분류(DNN, 나이브 베이즈와 비교) | 명령줄 완료, 편집기 연결은 12/7~12/9 |
| 품질 | 자체 테스트 202개, AddressSanitizer, GitHub Actions 3개 OS | 계속 |

## 폴더 구조

```
README.md
Reports/                 제안서, 진척 보고서 (PDF)
Sources/
  Makefile               make, make test, make asan
  build_windows.bat      Windows에서 make 없이 빌드
  bin/                   미리 빌드한 실행 파일 (terdoc: macOS, terdoc.exe: Windows)
  src/
    main.cpp             프로그램 시작점, 명령줄 옵션
    terminal/            터미널 입출력, 키 해석, 화면 부분 갱신
    text/                UTF-8, 글자 폭
    input/               한글 두벌식 조합기
    edit/                편집기, piece table, 되돌리기 명령, 찾기·바꾸기
    file/                문서 저장, 입력 기록
    ai/                  토큰 나누기, 검색 색인, DNN, 분류기, 평가 지표, AI 명령
  tests/                 자체 테스트 러너와 테스트 (*_test.cpp)
  data/
    reports/             예시 장애 보고서 24개 (.tdoc)
    queries.tsv          검색·조치 초안 평가 질의 40개와 정답 파일
    train.tsv            분류 학습 문장 180개 (유형 6개 × 30)
    test.tsv             분류 평가 문장 60개 (유형 6개 × 10, 학습에 쓰지 않음)
    logs/web-03.log      로그 요약 시연용 가상 로그 1,200줄 (700줄 뒤에 디스크가 가득 참)
    loghub/              로그 묶음 평가용 Loghub 공개 표본 8개 (각 2,000줄과 정답 템플릿)
```

## 실행 방법

아래 명령은 모두 `Sources` 폴더에서 실행합니다.

### 1. 미리 빌드한 실행 파일로 바로 실행

```bash
cd Sources
./bin/terdoc --version
```

Windows(PowerShell 또는 명령 프롬프트):

```
cd Sources
bin\terdoc.exe --version
```

- `bin/terdoc`은 macOS용(Apple Silicon과 Intel 모두, macOS 11 이상)입니다.
- `bin/terdoc.exe`는 Windows 10 이상용입니다. 한글이 깨지면 Windows Terminal에서 실행합니다.
- 브라우저로 내려받은 macOS 실행 파일이 열리지 않으면 `xattr -d com.apple.quarantine bin/terdoc`을 한 번 실행합니다.

### 2. 직접 빌드

macOS·Linux (g++ 또는 clang++, make):

```bash
cd Sources
make          # build/terdoc, build/terdoc_tests
make test     # 테스트 실행
```

Windows (MSYS2 UCRT64의 g++와 make):

```
cd Sources
make
make test
```

make가 없으면 `build_windows.bat`을 실행합니다. 결과는 `build\terdoc.exe`입니다.
아래 시연 명령의 `./bin/terdoc`은 직접 빌드했다면 `./build/terdoc`으로 바꿉니다.

## 시연 순서

### ① 문서 편집 (한글 입력, 저장, 찾기·바꾸기)

```bash
./bin/terdoc 시연.tdoc
```

- 키보드가 영문 상태여도 한글이 조합됩니다(`dkssud` → 안녕). `Ctrl+K`로 한/영을 바꿉니다.
- 화면 맨 아래 상태 표시줄에 파일 이름, 수정 여부, 안내, [한글]/[영문], 쪽 번호와 쪽 수(예: `1/2쪽`), 글자 수(서식·정렬 표시와 쪽 나눔 줄, 줄바꿈은 세지 않음), 줄·칸이 나옵니다. 화면 폭이 좁으면 쪽·글자 수는 빠집니다.

| 키 | 동작 |
|---|---|
| `Ctrl+S` / `Ctrl+Q` | 저장 / 끝내기 (저장하지 않았으면 한 번 더 누름). 저장할 때마다 본문이 바뀌었으면 `문서.tdoc.versions` 폴더에 버전을 남김 |
| `Ctrl+K` | 한/영 전환 |
| `Ctrl+T` | 장애 보고서 양식을 넣음(제목, 일시, 장비, 유형, 영향과 증상·원인·조치·재발 방지 칸). 일시는 지금 시각, 장비는 이 컴퓨터 이름, 유형은 아래 분류로 채움. 글이 있으면 맨 위에 머리만 넣고, 양식이 이미 있으면 유형 칸만 다시 채움 |
| 방향키, `Home`/`End`, `PgUp`/`PgDn`, `Ctrl+Home`/`Ctrl+End` | 커서 이동 |
| `Shift+방향키` 또는 `Ctrl+B` | 블록 선택 (`Ctrl+A` 전체 선택) |
| `Ctrl+C` / `Ctrl+X` / `Ctrl+V` | 복사 / 잘라내기 / 붙여넣기 |
| `Ctrl+E` / `Ctrl+U` | 선택한 글을 굵게 / 밑줄. 본문에는 `**굵게**`, `__밑줄__`로 저장하고 화면에서는 표시를 흐리게, 안쪽 글을 굵게·밑줄로 보여 줌. 다시 누르면 끔(한 줄 안에서만) |
| `Ctrl+D` | 커서가 있는 문단(한 줄)의 정렬을 왼쪽 → 가운데 → 오른쪽 순서로 바꿈. 본문에는 줄 앞뒤 화살표로 저장함(가운데 `->글<-`, 오른쪽 `->글->`) |
| `Ctrl+P` | 커서 자리에서 쪽을 나눔. `--- 쪽 나눔 ---`만 있는 줄을 넣고, 화면에서는 흐린 선으로 쪽 경계를 보여 줌. Ctrl+Z 한 번에 되돌림 |
| `Ctrl+O` | 남긴 버전 목록(새 버전부터, 번호·시각·글자 수·해시 앞 8자리)을 아래 창에 보여 줌. ↑↓로 고르고 Enter로 그 버전으로 되돌림(Ctrl+Z 한 번에 취소). 버전 파일의 SHA-256이 목록과 다르면 되돌리지 않음. 창을 열 때 해시 체인을 검사해 바뀐 버전에 `[목록이 바뀜]`·`[파일이 바뀜]`·`[파일 없음]`을 붙임 |
| `Ctrl+W` | 명령 기록: 입력한 명령을 실행해 결과(표준 출력과 오류 출력, 종료 코드)를 실행 시각·명령과 함께 커서 자리(다음 줄)에 넣음. `@파일 시작-끝`(예: `@app.log 120-140`)은 로그 파일의 그 구간만 한 줄씩 읽어 넣음. `#파일 [시작-끝]`(예: `#data/logs/web-03.log`)은 로그 요약을 넣음(⑤ 참고). 한 기록은 200줄까지. 머리 줄에 SHA-256 앞 16자리를 적어 `--verify`가 기록을 고쳤는지 검사함. Ctrl+Z 한 번에 되돌림 |
| `Ctrl+Z` / `Ctrl+Y` | 되돌리기 / 다시 실행 |
| `Ctrl+F` | 찾기: 글을 입력하고 `Enter`·`↓` 다음, `↑` 이전, `Esc` 끝. `Ctrl+G` 다음 찾기 |
| `Ctrl+R` | 바꾸기: `Tab`으로 찾을 글과 바꿀 글 칸을 오가고, `Enter` 바꾸고 다음, `Ctrl+A` 모두 바꾸기 |
| `Ctrl+L` | 커서가 있는 문단과 비슷한 지난 기록 3개를 아래 창에 보여 줌(문서가 있는 폴더의 보고서에서 BM25로 찾음). `↑`·`↓` 고르기, `Enter` 출처와 함께 인용 넣기, `Esc` 닫기 |
| `Ctrl+N` | 조치 초안: 문서의 증상 칸(없으면 지금 문단), 로그 요약, 장애 유형으로 비슷한 지난 보고서의 조치 문장 3개를 골라 아래 창에 보여 줌(⑥ 참고). `Enter`로 고른 문장을 `(출처: r01_disk_log_full.tdoc 4번 문단, 1번 버전, 검증됨)`과 함께 넣음 |

예시 보고서를 열어 볼 수도 있습니다: `./bin/terdoc data/reports/r01_disk_log_full.tdoc`

버전 목록(`index.txt`)의 줄마다 해시 체인 값(앞 줄의 체인 값과 이 줄의 번호·시각·글자 수·해시로 구한 SHA-256)을 붙입니다. `terdoc --verify 문서.tdoc`은 모든 버전을 검사해 처음 바뀐 버전 번호를 보여 주고, 문서 안의 명령·로그 기록(Ctrl+W)도 해시를 다시 구해 바뀐 기록의 줄을 보여 줍니다(소스에서 빌드한 `build/terdoc`부터 있음).

지금 폴더에 `model.bin`(아래 ④의 `--train`으로 저장)이 있으면 상태 표시줄 오른쪽에 문서의 장애 유형이 나옵니다(예: `[유형 디스크 97%]`).
가장 높은 확률이 0.5 미만이면 하나로 정하지 않고 `[유형 미정: 네트워크 41%·DB 33%]`처럼 후보 2개를 보여 줍니다.

### ② 강제 종료 후 복구

1. `./bin/terdoc 복구.tdoc`으로 열고 글을 몇 자 입력합니다. 저장하지 않습니다.
2. 터미널 창을 닫거나, 다른 터미널에서 `pkill terdoc`으로 강제 종료합니다.
3. 다시 `./bin/terdoc 복구.tdoc`을 열면 상태 표시줄에 "강제 종료 전 입력 n개를 복구함"이 나오고 입력한 글이 보입니다.

### ③ 비슷한 장애 찾기 (AI 도우미, RAG의 검색 단계)

```bash
./bin/terdoc --search data/reports "로그가 쌓여서 디스크 공간이 없어요"
```

지난 보고서 24개를 문단 120개로 나눠 색인하고, 질의와 가장 비슷한 문단을 파일마다 하나씩 3개까지 보여 줍니다.
질의의 "디스크가/디스크를"처럼 조사가 달라도 음절 2-gram(디스, 스크)이 같아 찾습니다.

```bash
./bin/terdoc --search data/reports "ㄷㅅㅋ"            # 초성 검색
./bin/terdoc --search data/reports "인증서 만료" tfidf  # 점수 방법 고르기: bm25(기본), tfidf, tf
./bin/terdoc --search-eval data/reports data/queries.tsv
```

`--search-eval`은 질의 40개마다 정답 파일의 순위를 표로 보여 주고, 토큰 나누기 2가지(수업의 공백 단어, 음절 2-gram)와
점수 3가지(TF 코사인, TF-IDF 코사인, BM25)의 P@1, Recall@3, MRR을 비교합니다.

### ④ 장애 유형 분류 (AI 도우미, DNN)

```bash
./bin/terdoc --train data/train.tsv data/test.tsv model.bin
./bin/terdoc --classify model.bin "디스크가 꽉 차서 로그를 못 씀"
./bin/terdoc --classify model.bin "인증서 갱신을 깜빡함"
```

`--train`은 학습 문장 180개로 DNN(입력 2048 → 32 → ReLU → 6 → Softmax)을 학습하고(1초 안쪽),
학습에 쓰지 않은 60문장으로 정확도, macro-F1, 혼동 행렬, 틀린 문장을 보여 준 뒤 모델을 저장합니다.
같은 데이터로 나이브 베이즈도 학습해 비교합니다. `--classify`는 저장한 모델로 유형별 확률을 보여 줍니다.

### ⑤ 로그 요약 (AI 도우미, Drain 로그 파서)

```bash
./build/terdoc --logs data/logs/web-03.log          # 파일 전체 요약
./build/terdoc --logs data/logs/web-03.log 1-600    # 앞 600줄만 (평소 구간이라 "많음"만 나옴)
./build/terdoc --log-eval data/loghub/*.csv         # Loghub 정답으로 묶음 정확도 비교
```

`--logs`는 로그 줄의 숫자가 든 토큰(시각, 번호, IP)을 `<*>`로 가린 뒤 Drain 방식(토큰 수와 앞 토큰 2개로 고정 깊이 트리를 내려가
같은 자리 토큰의 비율이 0.5 이상인 묶음에 넣음)으로 묶고, 구간의 앞 절반과 뒤 절반을 비교해 새로 나온 묶음, 3배 이상 늘어난 묶음,
오류 낱말이 든 묶음을 `[로그 요약]` 기록으로 보여 줍니다. 편집기에서는 Ctrl+W에 `#data/logs/web-03.log`를 입력하면 같은 기록이 문서에 들어가고,
`--verify`가 해시로 기록을 고쳤는지 검사합니다.

`--log-eval`은 Loghub 표본마다 숫자만 가린 뒤 글이 같은 줄끼리 묶는 단순한 방법과 Drain의 묶음 정확도(정답과 묶음의 줄이 정확히 같은 줄의 비율)를
비교하고, 모든 줄을 한 번에 요약하는 시간을 보여 줍니다. `--st 0.4`처럼 묶는 기준을 바꿔 볼 수 있습니다.

### ⑥ 근거 검증 조치 초안 (AI 도우미, BM25 + MMR + 해시 체인)

```bash
./build/terdoc --draft data/reports 보고서.tdoc     # 보고서의 증상으로 조치 문장 3개 고르기
./build/terdoc --draft-eval data/reports data/queries.tsv
```

`--draft`는 문서의 증상 칸, `[로그 요약]` 기록의 낱말, (모델 파일을 주면) 장애 유형으로 질의를 만들고, 지난 보고서 중 점수가 높은 5개의
"조치" 칸을 문장으로 나눈 뒤 MMR(λ=0.7)로 서로 겹치지 않는 3문장을 고릅니다. 문장을 새로 만들지 않고 지난 보고서의 문장을 그대로 씁니다.
근거 보고서마다 Ctrl+S로 남긴 버전 목록의 해시 체인과 마지막 버전의 해시를 지금 파일과 비교해 `검증됨`, `버전 없음`을 붙이고,
저장 뒤 바뀌었거나 체인이 끊긴 보고서의 문장은 빼고 몇 개를 뺐는지 알려 줍니다.

`--draft-eval`은 질의 40개로 점수 순과 MMR의 Hit@3(정답 보고서의 문장이 3개 안에 든 비율)과 고른 문장끼리 비슷한 정도를 비교하고,
보고서 사본에 버전을 남긴 뒤 일부를 고쳐 바뀐 근거의 문장을 내지 않는지 셉니다.

검증 상태를 직접 보려면 보고서를 복사한 폴더에서 해 봅니다.

```bash
cp -r data/reports /tmp/reports
./build/terdoc /tmp/reports/r01_disk_log_full.tdoc     # Ctrl+S로 버전을 남기고 Ctrl+Q
echo "서버를 재부팅함." >> /tmp/reports/r01_disk_log_full.tdoc   # 저장 뒤 고침 → 다음 초안에서 빠짐
```

## 테스트

```bash
make test                                 # 전체 테스트 (229개)
./build/terdoc_tests SearchIndex          # 이름에 SearchIndex가 들어간 테스트만
./build/terdoc_tests --verbose Tokenizer  # 통과한 확인도 식(입력), 기대값, 실제값을 모두 출력
make asan                                 # AddressSanitizer로 메모리 오류 검사
```

`--verbose` 출력 예:

```
[ RUN      ] Tokenizer.SplitsHangulIntoSyllableBigrams
    [통과] Tokenize("디스크가 가득 참")
        기대값: {"디스", "스크", "크가", "가득", "참"}
        실제값: {"디스", "스크", "크가", "가득", "참"}
[       OK ] Tokenizer.SplitsHangulIntoSyllableBigrams
```

| 테스트 묶음 | 개수 | 확인하는 것 |
|---|---|---|
| Utf8, DisplayWidth | 10 | UTF-8 변환, 한글 2칸 폭 |
| KeyDecoder | 12 | 방향키·Ctrl 조합·UTF-8 글자 해석 |
| HangulComposer | 8 | 두벌식 조합, 겹받침, 받침 이동, 자모 지우기 |
| PieceTable | 7 | 넣기·지우기, 조각 이어 붙이기, 변경 기록 |
| CursorMotion, Screen | 8 | 커서 이동, 바뀐 줄만 다시 그리기 |
| Editor | 42 | 키 입력부터 화면까지, 블록·복사·되돌리기·찾기·바꾸기, 비슷한 기록 창, 조치 초안 창, 유형 표시, 보고서 양식, 굵게·밑줄, 문단 정렬, 쪽 나누기, 쪽·글자 수 표시, 버전 남기기와 되돌리기, 명령 기록 넣기, 로그 요약 넣기 |
| EditCommand | 7 | 되돌리기 명령 객체 |
| DocumentFile, InputJournal, JournalWriter, JournalReplay | 19 | 저장·열기, 입력 기록, 강제 종료 후 복구 |
| Sha256 | 2 | SHA-256 표준 테스트 벡터(FIPS 180-2), 나눠 넣기 |
| VersionStore | 6 | 버전 남기기(같은 본문은 건너뜀), 목록, 지난 버전 읽기와 해시 확인, 잘못된 목록 거부, 해시 체인과 변조 위치 검사, 1판 목록 읽기와 --verify 출력 |
| CommandRecord | 8 | 명령·로그 구간·로그 요약 입력 해석, 출력 다듬기와 200줄 제한, 기록 형식과 해시, 바뀐 기록 찾기, 로그 구간만 읽기, 셸 명령과 종료 코드, --verify의 기록 검사 |
| TextSearch | 6 | 찾기 다음·이전·개수 |
| TextFormat | 9 | 굵게·밑줄 표시 짝 찾기(한 줄 안), 켜기·끄기, 잘못된 선택, 문단 정렬 표시 읽기·바꾸기, 쪽 나눔 줄과 쪽 번호, 표시를 뺀 글자 수 |
| ReportTemplate | 5 | 장애 보고서 양식, 시각 형식, 장비 이름, 유형 칸(0.5 미만이면 후보), 머리 칸 찾기 |
| Tokenizer | 8 | 음절 2-gram, 영문 소문자, 초성 |
| SearchIndex | 11 | 문단 나누기, 역색인, TF·TF-IDF(수업 예제 값), BM25, 초성 검색 |
| Metrics | 3 | P@k, Recall@k, 역순위, 정확도, F1, 혼동 행렬 |
| NeuralNet | 8 | Softmax, Dense, ReLU, He 초기화, 역전파 기울기 검사, XOR 학습, 저장 |
| TextClassifier | 7 | 데이터 읽기, 해싱 특징, 나이브 베이즈, DNN 학습·저장, 예시 데이터 정확도 |
| ReportAssistant | 3 | 편집기에서 비슷한 기록 찾기(지금 문서 빼기), 인용 글과 출처 |
| TypeGuesser | 4 | 상태 표시줄 유형(0.5 미만이면 후보 2개), 모델 읽기 |
| AiCommands | 8 | --search, --search-eval, --train, --classify, --log-eval, --draft, --draft-eval 출력과 오류 |
| LogParser | 9 | 토큰 나누기와 숫자 가리기, Drain 묶기와 <*> 표시, 묶는 기준 0.5 경계, 토큰 수·앞 토큰 가지, 자식 수 한도, 단순 묶기, 묶음 정확도, CSV 읽기 |
| LogSummary | 5 | 새로 나옴·급증·많음, 급증의 배수와 최소 건수, 오류 낱말과 질의, 요약 기록의 해시와 변조 검사, 로그 파일 구간 읽기 |
| ActionDraft | 7 | 문장 나누기(0.1% 같은 숫자는 끊지 않음), 보고서 칸 읽기(두 모양), 증상·요약·유형 질의, MMR과 점수 순, 근거 검증 4가지 상태, 바뀐 근거 빼기와 출처, 양식 모양의 조치 칸 |
| Random | 4 | 운영체제마다 같은 난수(mt19937, 정규분포, 섞기) |
| TestRunner | 3 | 테스트 도구 자체 |

GitHub Actions가 push마다 Ubuntu, macOS, Windows에서 빌드와 테스트를 실행하고, Ubuntu에서 AddressSanitizer 검사를 합니다.

## 예시 데이터에 대해

`Sources/data`의 보고서와 문장은 이 프로젝트를 위해 직접 만든 가상의 장애 기록입니다(실제 회사 기록이 아님).
보고서는 유형 6개(디스크, 메모리, 네트워크, DB, 인증, 배포)마다 4개씩이고(r13~r24는 비슷한 장애가 다시 난 경우를 넣으려고 더함), 문장은 유형마다 학습 30개와 평가 10개입니다.
양이 작아 정확도 수치는 이 데이터에서의 결과이며, 다른 데이터에서 같은 수치가 나온다는 뜻은 아닙니다.
`data/logs/web-03.log`도 로그 요약 시연을 위해 만든 가상 로그입니다.

`data/loghub`의 표는 Loghub(https://github.com/logpai/loghub)의 `*_2k.log_structured.csv`를 그대로 받은 것입니다.
Loghub 라이선스(`data/loghub/LICENSE_LOGHUB.txt`)에 따라 출처를 밝히며, 논문은 다음과 같습니다.
Jieming Zhu, Shilin He, Pinjia He, Jinyang Liu, Michael R. Lyu. Loghub: A Large Collection of System Log Datasets for AI-driven Log Analytics. In ISSRE, 2023.
