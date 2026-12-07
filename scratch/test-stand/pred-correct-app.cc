#include "pred-correct-app.h"
#include "ns3/log.h"
#include "ns3/simulator.h"

#include <cmath>
#include <algorithm>
#include <iomanip>

namespace ns3 {

NS_LOG_COMPONENT_DEFINE ("PredCorrectApp");

TypeId
PredCorrectApp::GetTypeId ()
{
  static TypeId tid = TypeId ("ns3::PredCorrectApp")
                        .SetParent<Object> ()
                        .SetGroupName ("test-stand");
  return tid;
}

PredCorrectApp::PredCorrectApp () = default;

PredCorrectApp::~PredCorrectApp ()
{
  if (m_os.is_open ())
    {
      m_os.close ();
    }
  if (m_pcOs.is_open ())
    {
      m_pcOs.close ();
    }
}

void
PredCorrectApp::SetAlphaMode (char mode)
{
  m_alphaMode = (mode == 'B' ? 'B' : 'A');
}

void
PredCorrectApp::SetThetaUseRatio (bool useRatio)
{
  m_thetaUseRatio = useRatio;
}

void
PredCorrectApp::SetThetaWindow (uint32_t k)
{
  m_thetaK = (k == 0 ? 10 : k);
}

void
PredCorrectApp::SetRho (double rho)
{
  m_rho = rho;
}

void
PredCorrectApp::SetUseMonotone (bool useMonotone)   // ← 新增函数
{
  m_useMonotone = useMonotone;
}

// 新增：配置复合 α 分段模式
void
PredCorrectApp::SetAlphaSegMode (uint32_t mode)
{
  // 允许的取值：0=关闭、1=三段平均、2=多段加权
  if (mode > 2)
    {
      mode = 0;
    }
  m_alphaSegMode = mode;
}


void
PredCorrectApp::SetOutputFile (const std::string& filename)
{
  m_outFile = filename;
  if (m_os.is_open ())
    {
      m_os.close ();
      m_headerWritten = false;
    }
}

void
PredCorrectApp::SetPcCsvName (const std::string& filename)
{
  m_pcCsvName = filename;
  if (m_pcOs.is_open ())
    {
      m_pcOs.close ();
      m_pcHeaderWritten = false;
    }
}

// ======= 新增：CWND 目标接口 =======

void
PredCorrectApp::SetCwndTargetMode (const std::string& mode)
{
  // 简单起见，直接保存字符串；具体解释在 OnProcessEnd 中处理
  m_cwndTargetMode = mode;
}

bool
PredCorrectApp::PopCwndTarget (double& cwndBytes)
{
  if (!m_hasLastCwndTarget)
    {
      return false;
    }
  cwndBytes           = m_lastCwndTargetB;
  m_hasLastCwndTarget = false;   // 只消费一次
  return true;
}

bool
PredCorrectApp::PeekLastFinRb (double& cwndFinRbB) const
{
  if (!m_hasLastFinRb)
    {
      return false;
    }
  cwndFinRbB = m_lastFinRbB;
  return true;
}


void
PredCorrectApp::SetCwndTargetFromMode (double cwndPredRbB,
                                       double cwndEB,
                                       double cwndFinE,
                                       double cwndFinRB,
                                       double cwndBeMinRttB,
                                       double cwndFinBeMinRttB)
{
  m_hasLastCwndTarget = false;
  m_lastCwndTargetB   = 0.0;

  auto set_if_valid = [this](double v) {
    if (std::isfinite (v) && v > 0.0)
      {
        m_lastCwndTargetB   = v;
        m_hasLastCwndTarget = true;
      }
  };

  if (m_cwndTargetMode == "pred_rb")
    {
      set_if_valid (cwndPredRbB);
    }
  else if (m_cwndTargetMode == "e")
    {
      set_if_valid (cwndEB);
    }
  else if (m_cwndTargetMode == "fin_e")
    {
      set_if_valid (cwndFinE);
    }
  else if (m_cwndTargetMode == "fin_rb")
    {
      set_if_valid (cwndFinRB);
    }
  else if (m_cwndTargetMode == "be_min")
    {
      // 使用 QoS-P-Corr 中的 CWND_BEminRTT(B)
      set_if_valid (cwndBeMinRttB);
    }
  else if (m_cwndTargetMode == "fin_be_min")
    {
      // 使用 QoS-P-Corr 中的 CWND_fin_BEminRTT(B)
      set_if_valid (cwndFinBeMinRttB);
    }
  // "none" 或其它非法字符串：保持 m_hasLastCwndTarget=false
}



void
PredCorrectApp::OnAck (uint64_t processId, double timeAckMs, double rttAckMs)
{
  m_procRtts[processId].push_back (rttAckMs);
  m_procTimes[processId].push_back (timeAckMs);
}

bool
PredCorrectApp::EnsureFile ()
{
  if (!m_os.is_open ())
    {
      // 和 QoS.csv 一样，每次运行程序都覆盖旧文件
      m_os.open (m_outFile.c_str (), std::ios::out);
      if (!m_os.good ())
        {
          return false;
        }
    }
  return true;
}


void
PredCorrectApp::WriteHeaderIfNeeded ()
{
  if (m_headerWritten)
    {
      return;
    }

  m_os << "process"
       << ",n_ack"
       << ",mono"
       << ",a"
       << ",b"
       << ",a_star"
       << ",theta"
       << ",alpha"
       << ",mode"
       << ",RTT_pred(ms)"
       << ",Bandwidth_E(Bpms)"
       << ",Bandwidth_RB(Bpms)"
       << ",CWND_E(B)"
       << ",CWND_corr_E(B)"
       << ",CWND_pred_RB(B)"
       << ",CWND_corr_RB(B)"
       << ",CWND_fin_E(B)"
       << ",CWND_fin_RB(B)"
       << ",CWND_BEminRTT(B)"
       << ",CWND_corr_BEminRTT(B)"
       << ",CWND_fin_BEminRTT(B)"
       << ",time_pred(ms)"
       << "\n";

  m_headerWritten = true;
}

bool
PredCorrectApp::EnsurePcFile ()
{
  if (!m_pcOs.is_open ())
    {
      m_pcOs.open (m_pcCsvName.c_str (), std::ios::out);
      if (!m_pcOs.good ())
        {
          return false;
        }
    }
  return true;
}

void
PredCorrectApp::WritePcHeaderIfNeeded ()
{
  if (m_pcHeaderWritten)
    {
      return;
    }
  m_pcOs << "process,time_ack(ms),RTT_ack(ms)\n";
  m_pcHeaderWritten = true;
}

bool
PredCorrectApp::IsMonotone (const std::vector<double>& rtts, int& monoSign) const
{
  monoSign = 0;
  if (rtts.size () < 2)
    {
      return false;
    }

  int pos = 0;
  int neg = 0;
  for (size_t i = 1; i < rtts.size (); ++i)
    {
      double d = rtts[i] - rtts[i - 1];
      if (d > 0)
        {
          ++pos;
        }
      else if (d < 0)
        {
          ++neg;
        }
    }

  if (pos == 0 && neg == 0)
    {
      monoSign = 0;
      return true;
    }
  if (pos > 0 && neg == 0)
    {
      monoSign = +1;
      return true;
    }
  if (pos == 0 && neg > 0)
    {
      monoSign = -1;
      return true;
    }
  return false;
}

void
PredCorrectApp::BuildWeights (size_t n, std::vector<double>& w) const
{
  w.assign (n, 0.0);
  if (n == 0)
    {
      return;
    }
    
  double sum = 0.0;
  for (size_t i = 1; i <= n; ++i)
    {
      double wi = std::pow (m_rho, static_cast<double> (n - i));
      w[i - 1] = wi;
      sum += wi;
    }
  if (sum <= 0)
    {
      for (size_t i = 0; i < n; ++i)
        {
          w[i] = 1.0 / static_cast<double> (n);
        }
    }
  else
    {
      for (size_t i = 0; i < n; ++i)
        {
          w[i] /= sum;
        }
    }
}

bool
PredCorrectApp::WeightedLinearFit (const std::vector<double>& y,
                                   const std::vector<double>& w,
                                   double& a,
                                   double& b) const
{
  const size_t n = y.size ();
  if (n == 0 || w.size () != n)
    {
      return false;
    }

  // x = 1..n
  long double Sw  = 0;
  long double Sx  = 0;
  long double Sy  = 0;
  long double Sxx = 0;
  long double Sxy = 0;

  for (size_t i = 0; i < n; ++i)
    {
      long double wi = w[i];
      long double xi = static_cast<long double> (i + 1);
      long double yi = static_cast<long double> (y[i]);

      Sw  += wi;
      Sx  += wi * xi;
      Sy  += wi * yi;
      Sxx += wi * xi * xi;
      Sxy += wi * xi * yi;
    }

  long double D = Sxx - (Sx * Sx) / Sw;
  if (Sw <= 0 || std::fabs (D) < 1e-12L)
    {
      a = 0.0;
      b = static_cast<double> (Sy / (Sw > 0 ? Sw : 1.0L));
      return false;
    }

  a = static_cast<double> ((Sxy - (Sx * Sy) / Sw) / D);
  b = static_cast<double> ((Sy - a * Sx) / Sw);
  return true;
}
/*
double
PredCorrectApp::ComputeTheta (double bRealNow, double bPredNow)
{
  if (!m_thetaUseRatio)
    {
      return 1.0;
    }

  m_histBReal.push_back (bRealNow);
  m_histBPred.push_back (bPredNow);
  while (m_histBReal.size () > m_thetaK)
    {
      m_histBReal.pop_front ();
    }
  while (m_histBPred.size () > m_thetaK)
    {
      m_histBPred.pop_front ();
    }

  if (m_histBReal.empty () || m_histBPred.empty ())
    {
      return 1.0;
    }

  long double ar = 0;
  long double ap = 0;
  for (double v : m_histBReal)
    {
      ar += v;
    }
  for (double v : m_histBPred)
    {
      ap += v;
    }

  if (ap <= 0)
    {
      return 1.0;
    }
  return static_cast<double> (ar / ap);
}
*/
double
PredCorrectApp::ComputeTheta (double /*bRealNow*/, double /*bPredNow*/)
{
  return 1.0;
}

// ===== α 计算辅助函数实现 =====

double
PredCorrectApp::ComputeAlphaFromAB (double aStar, double b) const
{
  double alpha = 1.0;
  if (m_alphaMode == 'A')
    {
      // 方案 A：α = 1 / (1 + a*)
      double denom = 1.0 + aStar;
      if (denom < 1e-9)
        {
          denom = 1e-9;
        }
      alpha = 1.0 / denom;
    }
  else
    {
      // 方案 B：α = b / (b + a*)
      double denom = b + aStar;
      if (std::fabs (denom) < 1e-9)
        {
          denom = (denom >= 0.0 ? 1e-9 : -1e-9);
        }
      alpha = b / denom;
    }
  return alpha;
}

double
PredCorrectApp::ComputeAlphaOnSegment (const std::vector<double>& ys) const
{
  const size_t n = ys.size ();
  if (n < 2)
    {
      // 点太少，就视为不做缩放
      return 1.0;
    }

  std::vector<double> w;
  BuildWeights (n, w);

  double a = 0.0;
  double b = 0.0;
  (void) WeightedLinearFit (ys, w, a, b);

  double a_star = a;
  if (a_star < -1.0)
    {
      a_star = -1.0;
    }

  return ComputeAlphaFromAB (a_star, b);
}

// 方式 1：三段平均 + 两段 α 取平均
double
PredCorrectApp::ComputeAlphaCompositeMode1 (const std::vector<double>& rtts,
                                            const std::vector<double>& timesMs,
                                            int& monoSign,
                                            double& aMeanOut) const
{
  const size_t n = rtts.size ();
  aMeanOut = 0.0;

  // 基本检查
  if (n < 2 || timesMs.size () != n)
    {
      monoSign = 0;
      return ComputeAlphaOnSegment (rtts); // 回退到原整段拟合
    }

  // n 很小就没必要三段
  if (n <= 2)
    {
      monoSign = 0;
      return ComputeAlphaOnSegment (rtts);
    }

  // 三段大小（与你原来一致）
  const size_t base = n / 3;
  const size_t rem  = n % 3;

  const size_t n1 = base + (rem > 0 ? 1u : 0u);
  const size_t n2 = base + (rem > 1 ? 1u : 0u);
  const size_t n3 = n - n1 - n2;

  auto meanRange = [](const std::vector<double>& v, size_t start, size_t count) {
    double s = 0.0;
    for (size_t i = 0; i < count; ++i) s += v[start + i];
    return s / static_cast<double> (count);
  };

  // 三段 RTT 均值
  const double RTT1 = meanRange (rtts,    0,      n1);
  const double RTT2 = meanRange (rtts,    n1,     n2);
  const double RTT3 = meanRange (rtts,    n1+n2,  n3);

  // 三段 time 均值（ms）
  const double T1 = meanRange (timesMs,   0,      n1);
  const double T2 = meanRange (timesMs,   n1,     n2);
  const double T3 = meanRange (timesMs,   n1+n2,  n3);

  // 单调性标记（仅用于输出，不影响 alpha）
  if (RTT1 <= RTT2 && RTT2 <= RTT3) monoSign = +1;
  else if (RTT1 >= RTT2 && RTT2 >= RTT3) monoSign = -1;
  else monoSign = 0;

  // 两段斜率：a = ΔRTT / Δt
  const double dt12 = T2 - T1;
  const double dt23 = T3 - T2;

  // 防御：时间差太小就回退（避免除零）
  if (std::fabs (dt12) < 1e-9 || std::fabs (dt23) < 1e-9)
    {
      monoSign = 0;
      return ComputeAlphaOnSegment (rtts);
    }

  const double a12 = (RTT2 - RTT1) / dt12;
  const double a23 = (RTT3 - RTT2) / dt23;

  aMeanOut = 0.5 * (a12 + a23);

  // 仍然沿用你现有“a* 下限保护”
  double a12_star = a12;
  if (a12_star < -1.0) a12_star = -1.0;

  double a23_star = a23;
  if (a23_star < -1.0) a23_star = -1.0;

  // 你项目里 mode=A，所以 b 传 0 不影响结果
  const double alpha1 = ComputeAlphaFromAB (a12_star, 0.0);
  const double alpha2 = ComputeAlphaFromAB (a23_star, 0.0);

  return 0.5 * (alpha1 + alpha2);
}

// 方式 2：按单调性切分为多段，每段算 α，再按 n_i 加权平均
double
PredCorrectApp::ComputeAlphaCompositeMode2 (const std::vector<double>& rtts,
                                            int& monoSign) const
{
  const size_t n = rtts.size ();
  if (n <= 2)
    {
      monoSign = 0;
      return ComputeAlphaOnSegment (rtts);
    }

  struct Segment
  {
    size_t begin;
    size_t end;   // 包含 end
  };

  std::vector<Segment> segs;
  segs.reserve (8);

  size_t start = 0;
  int    dir   = 0; // +1 上升, -1 下降, 0 未定

  for (size_t i = 1; i < n; ++i)
    {
      const double diff = rtts[i] - rtts[i - 1];
      int stepDir = 0;
      if (diff > 0.0)      stepDir = +1;
      else if (diff < 0.0) stepDir = -1;
      else                 stepDir = 0;

      if (stepDir == 0)
        {
          // 平段不改变方向
          continue;
        }

      if (dir == 0)
        {
          dir = stepDir;
          continue;
        }

      if (stepDir == dir)
        {
          // 方向没变
          continue;
        }

      // 出现方向改变：在 i-1 处作为“拐点”，
      // 先把 [start, i-1] 作为一段，下一段从 i-1 开始（拐点属于两段）
      const size_t turn = i - 1;
      if (turn > start)
        {
          segs.push_back (Segment { start, turn });
          start = turn;
        }
      dir = stepDir;
    }

  // 收尾
  if (start < n - 1)
    {
      segs.push_back (Segment { start, n - 1 });
    }
  else if (segs.empty ())
    {
      // 极端情况：全是平段
      segs.push_back (Segment { 0, n - 1 });
    }

  double sumWeightedAlpha = 0.0;
  size_t totalPoints      = 0;

  for (const auto& s : segs)
    {
      if (s.end <= s.begin)
        {
          continue;
        }

      const size_t len = s.end - s.begin + 1;
      totalPoints += len;

      std::vector<double> ys;
      ys.reserve (len);
      for (size_t i = s.begin; i <= s.end; ++i)
        {
          ys.push_back (rtts[i]);
        }

      double alpha_i = ComputeAlphaOnSegment (ys);
      sumWeightedAlpha += static_cast<double> (len) * alpha_i;
    }

  if (totalPoints == 0)
    {
      monoSign = 0;
      return 1.0;
    }

  monoSign = 0;
  // 这里按你的公式：α = (1/n) Σ (n_i · α_i)，分母用的是整体样本数 n
  return sumWeightedAlpha / static_cast<double> (n);
}



void
PredCorrectApp::OnProcessEnd (uint64_t processId,
                              double   timePredMs,
                              double   rttPredMs,
                              double   bRealBpms,
                              double   bEbpms,
                              double   cwndPredRbB,
                              double   cwndEB,
                              double   cwndBeMinRttB,
                              uint32_t /*ackCount*/,
                              bool     dropDuringProcess)
{
  // -------- 取出本次 process 收集到的 RTT 样本 --------
  auto itR = m_procRtts.find (processId);
  const std::vector<double> rtts =
    (itR == m_procRtts.end () ? std::vector<double> {} : itR->second);

  auto itT = m_procTimes.find (processId);
  const std::vector<double> times =
    (itT == m_procTimes.end () ? std::vector<double> {} : itT->second);
  
  const size_t n = rtts.size ();

  const double bwE  = bEbpms;
  const double bwRB = (rttPredMs > 0.0 ? (cwndPredRbB / rttPredMs) : 0.0);

  // -------- 打开 / 写表头 --------
  if (!EnsureFile ())
    {
      return;
    }
  WriteHeaderIfNeeded ();

  // ========== 情况 1：ACK 个数不足 2，不做修正 ==========
  if (n < 2)
    {
      m_os << processId << "," << n << ","
           << "none" << ","
           << "none,none,none,none,none,"
           << (m_alphaMode == 'B' ? 'B' : 'A') << ","
           << rttPredMs << ","
           << bwE << "," << bwRB << ","
           << cwndEB << "," << "none" << ","
           << cwndPredRbB << "," << "none" << ","
           << cwndEB << "," << cwndPredRbB << ","
           << cwndBeMinRttB << "," << "none" << "," << cwndBeMinRttB << ","
           << timePredMs << "\n";
      m_os.flush ();
      
      // 不修正 CWND，保持 NewReno 的 CWND 发展
      SetCwndTargetFromMode (cwndPredRbB,   // CWND_pred_RB(B)
                             cwndEB,        // CWND_E(B)
                             cwndEB,        // CWND_fin_E(B)
                             cwndPredRbB,   // CWND_fin_RB(B)
                             cwndBeMinRttB, // CWND_BEminRTT(B)
                             cwndBeMinRttB);// CWND_fin_BEminRTT(B)
      
      m_lastFinRbB   = cwndPredRbB;
      m_hasLastFinRb = true;
      return;
    }

  // ========== 情况 2：单调性判断（可开关 + 复合模式） ==========
  int  monoGlobal = 0;
  bool isMonotone = false;
  if (m_useMonotone)
    {
      isMonotone = IsMonotone (rtts, monoGlobal);

      // 若要求“单调”，且 RTT 不单调、且没开复合模式 => 保持 V10.0 行为：直接放弃修正
      if (!isMonotone && m_alphaSegMode == 0)
        {
          m_os << processId << "," << n << ","
               << "none" << ","
               << "none,none,none,none,none,"
               << (m_alphaMode == 'B' ? 'B' : 'A') << ","
               << rttPredMs << ","
               << bwE << "," << bwRB << ","
               << cwndEB << "," << "none" << ","
               << cwndPredRbB << "," << "none" << ","
               << cwndEB << "," << cwndPredRbB << ","
               << cwndBeMinRttB << "," << "none" << "," << cwndBeMinRttB << ","
               << timePredMs << "\n";
          m_os.flush ();
          
          SetCwndTargetFromMode (cwndPredRbB,
                                 cwndEB,
                                 cwndEB,
                                 cwndPredRbB,
                                 cwndBeMinRttB,
                                 cwndBeMinRttB);
          return;
        }
    }

  // ========== 情况 3：整段 RTT 做一次加权线性拟合，得到全局 a,b ==========
  std::vector<double> w;
  BuildWeights (n, w);

  double a = 0.0;
  double b = 0.0;
  (void) WeightedLinearFit (rtts, w, a, b); // 失败时内部会把 a=0, b=均值

  int monoOut = 0;
  if (!m_useMonotone)
    {
      // 不看单调性时，mono 用斜率 a 的符号来表示整体趋势
      const double eps = 1e-9;
      if (a > eps)
        {
          monoOut = 1;
        }
      else if (a < -eps)
        {
          monoOut = -1;
        }
      else
        {
          monoOut = 0;
        }
    }
  else if (isMonotone)
    {
      // 全段 RTT 单调：mono 直接用 IsMonotone 的结果
      monoOut = monoGlobal;
    }
  else
    {
      // RTT 不单调但启用了复合模式：整体单调性无意义，用 0 标
      monoOut = 0;
    }

  // a* = max{-1, a}
  double a_star = a;
  if (a_star < -1.0)
    {
      a_star = -1.0;
    }

  // θ 当前设为常数 1
  const double theta = ComputeTheta (bRealBpms, bwE);

  // ========== 情况 4：根据模式计算 α ==========
  double alpha = 1.0;

  if (!m_useMonotone)
    {
      // 完全不使用单调性约束：直接用整段 RTT 的 a*,b 算 α
      alpha = ComputeAlphaFromAB (a_star, b);
    }
  else if (isMonotone)
    {
      // RTT 全段单调：行为与 V10.0 相同
      alpha = ComputeAlphaFromAB (a_star, b);
    }
  else
    {
      // RTT 不单调 && m_useMonotone == true && m_alphaSegMode != 0
      if (m_alphaSegMode == 1)
        {
          int dummy = 0;
          double aMean = 0.0;
          alpha = ComputeAlphaCompositeMode1 (rtts, times, dummy, aMean);
          monoOut = 0;

          // 为了 QoS-P-Corr 的 a/a_star 字段更有意义（可选但建议）
          a = aMean;
          a_star = a;
          if (a_star < -1.0) a_star = -1.0;
          b = 0.0;
        }
      else if (m_alphaSegMode == 2)
        {
          int dummy = 0;
          alpha = ComputeAlphaCompositeMode2 (rtts, dummy);
          monoOut = 0;
        }
      else
        {
          // 理论上不会走到这里，防御性兜底：退回整段模式
          alpha = ComputeAlphaFromAB (a_star, b);
        }
    }

  // ========== 关键：CWND = α · RTT_pred · B ==========
  // 调用方已经把 cwndEB = RTT_pred · B_E,
  //                   cwndPredRbB = RTT_pred · B_RB,
  //                   cwndBeMinRttB = B_E · RTT_min
  const double cwndCorrE     = alpha * cwndEB;
  const double cwndCorrRB    = alpha * cwndPredRbB;
  const double cwndCorrBeMin = alpha * cwndBeMinRttB;

  const double cwndFinE      = cwndCorrE;
  double cwndFinRB = cwndCorrRB;
  if (dropDuringProcess && n >= 2 && bwRB > 0.0)
    {
      size_t k = static_cast<size_t>(std::ceil (0.1 * static_cast<double>(n)));
      if (k < 1) k = 1;
      if (k > n) k = n;

      const size_t startIdx = n - k;
      std::vector<double> tail (rtts.begin () + startIdx, rtts.end ());
      std::sort (tail.begin (), tail.end ());

      double rttRep = 0.0;
      if (tail.size () % 2 == 1)
        {
          rttRep = tail[tail.size () / 2];
        }
      else
        {
          const size_t mid = tail.size () / 2;
          rttRep = 0.5 * (tail[mid - 1] + tail[mid]);
        }

      const double cwndBaseRb = bwRB * rttRep;
      cwndFinRB = alpha * cwndBaseRb;
     }
  const double cwndFinBeMin  = cwndCorrBeMin;

  // ======== 写 QoS-P-Corr.csv 一行 ========
  m_os << processId << "," << n << ","
       << monoOut << ","
       << a << "," << b << ","
       << a_star << ","
       << theta << ","
       << alpha << ","
       << (m_alphaMode == 'B' ? 'B' : 'A') << ","
       << rttPredMs << ","
       << bwE << "," << bwRB << ","
       << cwndEB << "," << cwndCorrE << ","
       << cwndPredRbB << "," << cwndCorrRB << ","
       << cwndFinE << "," << cwndFinRB << ","
       << cwndBeMinRttB << "," << cwndCorrBeMin << "," << cwndFinBeMin << ","
       << timePredMs << "\n";

  m_os.flush ();
  
  m_lastFinRbB   = cwndFinRB;
  m_hasLastFinRb = true;
  

  // ======== 把本次“最终 CWND”交给 TcpAgentApp，用于下一个区间 ========
  SetCwndTargetFromMode (cwndPredRbB,   // CWND_pred_RB(B)
                         cwndEB,        // CWND_E(B)
                         cwndFinE,      // CWND_fin_E(B)
                         cwndFinRB,     // CWND_fin_RB(B)
                         cwndBeMinRttB, // CWND_BEminRTT(B)
                         cwndFinBeMin); // CWND_fin_BEminRTT(B)
  
  m_procRtts.erase (processId);
  m_procTimes.erase (processId);
}




} // namespace ns3
