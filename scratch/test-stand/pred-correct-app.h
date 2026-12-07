#pragma once

#include "ns3/object.h"
#include "ns3/ptr.h"
#include "ns3/type-id.h"

#include <map>
#include <deque>
#include <vector>
#include <string>
#include <fstream>

namespace ns3 {

class PredCorrectApp : public Object
{
public:
  static TypeId GetTypeId ();
  PredCorrectApp ();
  ~PredCorrectApp () override;

  void SetAlphaMode (char mode);
  void SetThetaUseRatio (bool useRatio);
  void SetThetaWindow (uint32_t k);
  void SetRho (double rho);

  // 是否使用“单调性”条件（原有）
  void SetUseMonotone (bool useMonotone);

  // 新增：选择“复合 α 分段模式”：0=关闭(保持 V10.0 行为)，1=三段+双α平均，2=按单调段加权
  void SetAlphaSegMode (uint32_t mode);

  void SetOutputFile (const std::string& filename);
  void SetPcCsvName (const std::string& filename);
  
  // 配置 CWND 目标来源（已有）
  void SetCwndTargetMode (const std::string& mode);

  // 读取并清空一次 CWND 目标（单位：字节），返回是否有目标（已有）
  bool PopCwndTarget (double& cwndBytes);
  
  bool PeekLastFinRb (double& cwndFinRbB) const;

  void OnAck (uint64_t processId, double timeAckMs, double rttAckMs);

  void OnProcessEnd (uint64_t processId,
                     double   timePredMs,
                     double   rttPredMs,
                     double   bRealBpms,
                     double   bEbpms,
                     double   cwndPredRbB,
                     double   cwndEB,
                     double   cwndBeMinRttB,
                     uint32_t ackCount,
                     bool     dropDuringProcess);

private:
  bool EnsureFile ();
  void WriteHeaderIfNeeded ();

  bool EnsurePcFile ();
  void WritePcHeaderIfNeeded ();

  bool IsMonotone (const std::vector<double>& rtts, int& monoSign) const;
    
  void BuildWeights (size_t n, std::vector<double>& w) const;
  bool WeightedLinearFit (const std::vector<double>& y,
                          const std::vector<double>& w,
                          double& a, double& b) const;
  double ComputeTheta (double bRealNow, double bPredNow);

  // ===== 新增：α 计算辅助函数 =====
  // 在给定 a* 和 b 的情况下，按 A/B 两种模式计算 α
  double ComputeAlphaFromAB (double aStar, double b) const;

  // 对一段 RTT 序列 ys 单独做拟合并计算 α
  double ComputeAlphaOnSegment (const std::vector<double>& ys) const;

  // 方式 1：三段平均 + 两段 α 取平均
  double ComputeAlphaCompositeMode1 (const std::vector<double>& rtts,
                                   const std::vector<double>& timesMs,
                                   int& monoSign,
                                   double& aMeanOut) const;

  // 方式 2：按单调性切分为若干段，按 n_i 进行加权平均
  double ComputeAlphaCompositeMode2 (const std::vector<double>& rtts,
                                     int& monoSign) const;

  void SetCwndTargetFromMode (double cwndPredRbB,
                              double cwndEB,
                              double cwndFinE,
                              double cwndFinRB,
                              double cwndBeMinRttB,
                              double cwndFinBeMinRttB);

private:
  std::string   m_outFile = "QoS-P-Corr.csv";
  std::ofstream m_os;
  bool          m_headerWritten = false;

  std::string   m_pcCsvName = "QoS-PC.csv";
  std::ofstream m_pcOs;
  bool          m_pcHeaderWritten = false;

  char     m_alphaMode     = 'A';
  bool     m_thetaUseRatio = true;
  bool     m_useMonotone   = true;
  uint32_t m_thetaK        = 10;
  double   m_rho           = 0.9;

  // 新增：复合 α 模式，0=关闭 1=方式1 2=方式2
  uint32_t m_alphaSegMode  = 0;

  std::deque<double> m_histBReal;
  std::deque<double> m_histBPred;

  std::map<uint64_t, std::vector<double>> m_procRtts;
  
  std::map<uint64_t, std::vector<double>> m_procTimes;  
  
  std::string m_cwndTargetMode   = "none";   // none/pred_rb/e/fin_e/fin_rb/...
  double      m_lastCwndTargetB  = 0.0;      // 上一次 process 的 CWND 目标（字节）
  bool        m_hasLastCwndTarget = false;   // 是否有未消耗的目标
  
  double      m_lastFinRbB       = 0.0;
  bool        m_hasLastFinRb     = false;
};

} // namespace ns3

