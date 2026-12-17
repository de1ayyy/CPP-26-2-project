// 직접 학습하는 작은 심층 신경망(DNN).
//
// 수업(13-2)에서는 Layer 부모 클래스와 Dense·ReLU·Sigmoid 자식 클래스로 forward만
// 계산하고, vector<Layer*>에 new로 만든 층을 넣은 뒤 delete로 지웠음.
// 여기서는 이를 응용해
//   - 층마다 backward(역전파)를 더해 기울기를 구하고 Adam으로 가중치를 직접 학습함.
//   - 출력은 Softmax 확률로 바꾸고, 손실은 교차 엔트로피를 씀.
//   - 층은 std::unique_ptr로 소유해 delete를 직접 쓰지 않음(가상 소멸자 필요).
//   - 가중치는 고정 시드의 mt19937과 직접 만든 정규분포(random.h)로 He 초기화해
//     실행마다, 그리고 운영체제마다 같은 결과가 나옴.
//   - 학습한 가중치를 파일로 저장하고 다시 불러옴.

#ifndef TERDOC_AI_NEURAL_NET_H_
#define TERDOC_AI_NEURAL_NET_H_

#include <cstddef>
#include <iosfwd>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace terdoc {

using Vector = std::vector<double>;

// Adam 최적화 설정. 기울기의 평균(1차)과 제곱 평균(2차)을 따로 기억해
// 가중치마다 알맞은 보폭으로 고침.
struct AdamOptions {
  double learning_rate = 0.005;
  double beta1 = 0.9;
  double beta2 = 0.999;
  double epsilon = 1e-8;
  // 가중치 감쇠(AdamW 방식): 고칠 때마다 가중치를 learning_rate × weight_decay만큼
  // 줄여 큰 가중치를 억누름(과적합을 줄임). 편향에는 쓰지 않음. 0이면 쓰지 않음
  double weight_decay = 0.0;
};

// 모든 층의 부모 클래스 (추상 클래스)
class Layer {
 public:
  virtual ~Layer() = default;  // 자식 클래스 객체를 부모 포인터로 지우기 위함
  virtual std::string Name() const = 0;
  // 입력으로 출력을 계산함. 역전파에 쓰려고 입력을 기억해 둠.
  virtual Vector Forward(const Vector& input) = 0;
  // 출력에 대한 기울기를 받아 입력에 대한 기울기를 돌려줌.
  // 가중치가 있는 층은 가중치 기울기를 더해 둠.
  virtual Vector Backward(const Vector& output_grad) = 0;
  // 더해 둔 기울기를 scale배 해서 Adam으로 가중치를 고치고, 기울기를 비움.
  // step은 1부터 세는 고친 횟수. 가중치가 없는 층은 할 일이 없음.
  virtual void Update(const AdamOptions& /*options*/, int /*step*/,
                      double /*scale*/) {}
  // 가중치를 저장하고 읽음 (가중치가 없는 층은 할 일이 없음)
  virtual void Save(std::ostream& /*out*/) const {}
  virtual bool Load(std::istream& /*in*/) { return true; }
};

// 완전 연결 층: 출력 = 가중치 × 입력 + 편향
class Dense : public Layer {
 public:
  // 가중치를 0으로 둠 (파일에서 읽을 때)
  Dense(int inputs, int outputs);
  // 가중치를 He 초기화함: 평균 0, 표준편차 sqrt(2 / 입력 수)인 정규분포
  Dense(int inputs, int outputs, std::mt19937& random);

  std::string Name() const override { return "Dense"; }
  Vector Forward(const Vector& input) override;
  Vector Backward(const Vector& output_grad) override;
  void Update(const AdamOptions& options, int step, double scale) override;
  void Save(std::ostream& out) const override;
  // 가중치와 편향만 읽음. 크기는 NeuralNet::Load가 먼저 읽고 층을 만듦
  bool Load(std::istream& in) override;

  int inputs() const { return inputs_; }
  int outputs() const { return outputs_; }
  // 테스트(기울기 검사)에서 가중치를 바꿔 보고 기울기를 읽기 위함
  double& weight(int output, int input) {
    return weights_[Index(output, input)];
  }
  double weight_grad(int output, int input) const {
    return weight_grad_[Index(output, input)];
  }
  double& bias(int output) { return bias_[output]; }
  double bias_grad(int output) const { return bias_grad_[output]; }

 private:
  std::size_t Index(int output, int input) const {
    return static_cast<std::size_t>(output) * inputs_ + input;
  }

  int inputs_;
  int outputs_;
  Vector weights_;  // outputs × inputs, 행 우선
  Vector bias_;
  Vector weight_grad_;
  Vector bias_grad_;
  // Adam이 기억하는 기울기 평균(m)과 제곱 평균(v)
  Vector weight_m_, weight_v_, bias_m_, bias_v_;
  Vector input_;  // 마지막 Forward의 입력
};

// ReLU: 음수는 0, 양수는 그대로
class ReLU : public Layer {
 public:
  std::string Name() const override { return "ReLU"; }
  Vector Forward(const Vector& input) override;
  Vector Backward(const Vector& output_grad) override;

 private:
  Vector input_;
};

// 점수(logit)를 합이 1인 확률로 바꿈. 가장 큰 값을 빼고 계산해 넘침을 막음.
Vector Softmax(const Vector& logits);

class NeuralNet {
 public:
  void Add(std::unique_ptr<Layer> layer);
  std::size_t size() const { return layers_.size(); }
  Layer& layer(std::size_t index) { return *layers_[index]; }

  // 마지막 층의 출력(logit)
  Vector Forward(const Vector& input);
  // 유형별 확률
  Vector Predict(const Vector& input);
  // 교차 엔트로피 손실 -log(정답 확률)
  double Loss(const Vector& input, int label);
  // 예제 하나로 손실을 구하고 역전파해 기울기를 더함. 손실을 반환함.
  // Softmax와 교차 엔트로피를 합친 기울기는 (확률 - 정답 원-핫 벡터)임.
  double Accumulate(const Vector& input, int label);
  // 더해 둔 기울기를 batch_size로 나눠(평균) 모든 층을 한 번 고침
  void Step(const AdamOptions& options, int batch_size);

  // 층 구성과 가중치를 저장하고 읽음 (리틀 엔디언 바이너리)
  void Save(std::ostream& out) const;
  bool Load(std::istream& in);

 private:
  std::vector<std::unique_ptr<Layer>> layers_;
  int step_ = 0;
};

}  // namespace terdoc

#endif  // TERDOC_AI_NEURAL_NET_H_
