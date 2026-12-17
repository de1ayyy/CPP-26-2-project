// 직접 만든 DNN(Dense, ReLU, Softmax, 역전파, Adam, 저장)을 확인함.

#include <cmath>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "ai/neural_net.h"
#include "test_runner.h"

using terdoc::Dense;
using terdoc::NeuralNet;
using terdoc::ReLU;
using terdoc::Vector;

namespace {

// 입력 4 → 은닉 5 → 출력 3인 작은 신경망
NeuralNet SmallNet(std::uint32_t seed) {
  std::mt19937 random(seed);
  NeuralNet net;
  net.Add(std::make_unique<Dense>(4, 5, random));
  net.Add(std::make_unique<ReLU>());
  net.Add(std::make_unique<Dense>(5, 3, random));
  return net;
}

// 가중치를 조금 바꿔 손실이 바뀌는 양으로 기울기를 어림함 (중앙 차분)
double NumericalGrad(NeuralNet& net, Dense& layer, int output, int input,
                     const Vector& x, int label) {
  const double h = 1e-5;
  double& w = layer.weight(output, input);
  const double original = w;
  w = original + h;
  const double plus = net.Loss(x, label);
  w = original - h;
  const double minus = net.Loss(x, label);
  w = original;
  return (plus - minus) / (2 * h);
}

}  // namespace

TEST(NeuralNet, SoftmaxGivesProbabilities) {
  const Vector p = terdoc::Softmax({0.0, std::log(3.0)});
  EXPECT_NEAR(p[0], 0.25, 1e-12);
  EXPECT_NEAR(p[1], 0.75, 1e-12);
  // 아주 큰 값도 넘치지 않음 (가장 큰 값을 빼고 계산)
  const Vector big = terdoc::Softmax({1000.0, 1000.0, 1000.0});
  EXPECT_NEAR(big[0] + big[1] + big[2], 1.0, 1e-12);
  EXPECT_NEAR(big[2], 1.0 / 3, 1e-12);
}

TEST(NeuralNet, DenseComputesWeightedSumPlusBias) {
  Dense dense(2, 1);
  dense.weight(0, 0) = 2.0;
  dense.weight(0, 1) = -1.0;
  dense.bias(0) = 0.5;
  EXPECT_EQ(dense.Forward({3.0, 4.0}), Vector({2.5}));  // 2×3 - 1×4 + 0.5
  EXPECT_EQ(dense.Forward({0.0, 0.0}), Vector({0.5}));  // 0인 입력은 건너뜀
}

TEST(NeuralNet, ReluBlocksNegativeValuesAndTheirGradients) {
  ReLU relu;
  EXPECT_EQ(relu.Forward({-1.0, 0.0, 2.0}), Vector({0.0, 0.0, 2.0}));
  EXPECT_EQ(relu.Backward({5.0, 5.0, 5.0}), Vector({0.0, 0.0, 5.0}));
}

TEST(NeuralNet, HeInitializationIsSeededAndScaled) {
  std::mt19937 a(7);
  std::mt19937 b(7);
  Dense first(200, 50, a);
  Dense second(200, 50, b);
  EXPECT_NEAR(first.weight(3, 4), second.weight(3, 4), 0.0);  // 같은 시드
  double sum_squares = 0.0;
  for (int o = 0; o < 50; ++o) {
    for (int i = 0; i < 200; ++i) sum_squares += first.weight(o, i) *
                                                 first.weight(o, i);
  }
  // 분산이 2 / 입력 수 = 0.01에 가까움
  EXPECT_NEAR(sum_squares / (50 * 200), 0.01, 0.001);
}

TEST(NeuralNet, BackpropagationMatchesNumericalGradient) {
  NeuralNet net = SmallNet(3);
  const Vector x = {0.5, -0.2, 0.0, 0.9};
  const int label = 2;
  net.Accumulate(x, label);
  Dense& first = static_cast<Dense&>(net.layer(0));
  Dense& last = static_cast<Dense&>(net.layer(2));
  for (int output = 0; output < 3; ++output) {
    for (int input = 0; input < 5; ++input) {
      EXPECT_NEAR(last.weight_grad(output, input),
                  NumericalGrad(net, last, output, input, x, label), 1e-6);
    }
  }
  for (int output = 0; output < 5; ++output) {
    for (int input = 0; input < 4; ++input) {
      EXPECT_NEAR(first.weight_grad(output, input),
                  NumericalGrad(net, first, output, input, x, label), 1e-6);
    }
  }
}

TEST(NeuralNet, LearnsXorWithHiddenLayer) {
  // XOR은 직선 하나로 나눌 수 없어 은닉층이 있어야 풀림.
  // 은닉 8개일 때 시드 1에서는 ReLU 일부가 꺼진 채 멈춰 4개 중 3개만 맞혔음
  // (시드 10개 중 8~9개만 성공). 16개로 늘리면 시드 10개 모두 성공함.
  std::mt19937 random(1);
  NeuralNet net;
  net.Add(std::make_unique<Dense>(2, 16, random));
  net.Add(std::make_unique<ReLU>());
  net.Add(std::make_unique<Dense>(16, 2, random));
  const std::vector<Vector> inputs = {{0, 0}, {0, 1}, {1, 0}, {1, 1}};
  const std::vector<int> labels = {0, 1, 1, 0};
  terdoc::AdamOptions adam;
  adam.learning_rate = 0.05;
  double first_loss = 0.0;
  double last_loss = 0.0;
  for (int step = 0; step < 300; ++step) {
    double loss = 0.0;
    for (int i = 0; i < 4; ++i) loss += net.Accumulate(inputs[i], labels[i]);
    net.Step(adam, 4);
    if (step == 0) first_loss = loss / 4;
    last_loss = loss / 4;
  }
  EXPECT_TRUE(last_loss < first_loss / 10);
  for (int i = 0; i < 4; ++i) {
    const Vector p = net.Predict(inputs[i]);
    EXPECT_EQ(p[1] > p[0] ? 1 : 0, labels[i]);
  }
}

TEST(NeuralNet, WeightDecayShrinksWeightsButNotBias) {
  // 기울기가 0이면 Adam 보폭도 0이라, 감쇠만 남아 가중치가
  // learning_rate × weight_decay 비율로 줄고 편향은 그대로임
  Dense dense(2, 1);
  dense.weight(0, 0) = 1.0;
  dense.weight(0, 1) = -2.0;
  dense.bias(0) = 0.5;
  dense.Forward({0.0, 0.0});
  dense.Backward({0.0});
  terdoc::AdamOptions adam;
  adam.learning_rate = 0.1;
  adam.weight_decay = 0.5;
  dense.Update(adam, 1, 1.0);
  EXPECT_NEAR(dense.weight(0, 0), 1.0 * (1 - 0.05), 1e-12);
  EXPECT_NEAR(dense.weight(0, 1), -2.0 * (1 - 0.05), 1e-12);
  EXPECT_NEAR(dense.bias(0), 0.5, 1e-12);
  // 감쇠 0이면 그대로
  adam.weight_decay = 0.0;
  dense.Backward({0.0});
  dense.Update(adam, 2, 1.0);
  EXPECT_NEAR(dense.weight(0, 0), 0.95, 1e-12);
}

TEST(NeuralNet, SavesAndLoadsSamePredictions) {
  NeuralNet net = SmallNet(5);
  std::stringstream file;
  net.Save(file);
  NeuralNet loaded;
  EXPECT_TRUE(loaded.Load(file));
  EXPECT_EQ(loaded.size(), std::size_t{3});
  EXPECT_EQ(loaded.layer(1).Name(), std::string("ReLU"));
  const Vector x = {0.1, 0.2, 0.3, 0.4};
  EXPECT_EQ(loaded.Forward(x), net.Forward(x));
}

TEST(NeuralNet, RejectsBrokenModelData) {
  std::stringstream empty;
  EXPECT_FALSE(NeuralNet().Load(empty));
  NeuralNet net = SmallNet(5);
  std::stringstream file;
  net.Save(file);
  const std::string bytes = file.str();
  std::stringstream cut(bytes.substr(0, bytes.size() / 2));  // 중간에 잘림
  EXPECT_FALSE(NeuralNet().Load(cut));
}
