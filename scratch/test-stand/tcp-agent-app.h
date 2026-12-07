#ifndef TCP_AGENT_APP_H
#define TCP_AGENT_APP_H

#include "ns3/application.h"
#include "ns3/address.h"
#include "ns3/event-id.h"
#include "ns3/ptr.h"
#include "ns3/nstime.h"
#include "ns3/tcp-header.h"
#include "ns3/tcp-socket-state.h"
#include "ns3/socket.h"
#include "ns3/packet-sink.h"

#include <fstream>
#include <chrono>
#include <deque>

#include "cwnd-predictor.h"
#include "experiment-data.h"
#include "channel-module.h"

namespace ns3 {

class TcpSocketBase;
class PredCorrectApp;

class TcpAgentApp : public Application
{
public:
  static TypeId GetTypeId (void);
  TcpAgentApp ();
  ~TcpAgentApp () override;

  void SetSink (Ptr<PacketSink> sink);
  void SetFiniteBytes(uint64_t n){m_finiteBytes=n;}
  uint64_t m_finiteBytes{0},m_acceptedBytes{0};
  void SetTcpAlgorithm(TypeId t){ m_algorithmType=t; }

  void SetCorrector (Ptr<PredCorrectApp> corr);

protected:
  void StartApplication () override;
  void StopApplication  () override;

private:
  void TrySendBurst ();
  void OnCanSend (Ptr<Socket> s, uint32_t);
  void DoNothing ();

  void OnTick ();

  void RttTracer (Time oldRtt, Time newRtt);
  void CwndTracer (uint32_t oldCwnd, uint32_t newCwnd);
  
  void CongStateTracer (TcpSocketState::TcpCongState_t oldState,
                       TcpSocketState::TcpCongState_t newState);
  void SsThreshTracer (uint32_t oldSsThresh, uint32_t newSsThresh);
  
  void TxTracer (Ptr<const Packet> p, const TcpHeader& h, Ptr<const TcpSocketBase> s);
  void RxTracer (Ptr<const Packet> p, const TcpHeader& h, Ptr<const TcpSocketBase> s);

  void IntegrateSegment (uint64_t t0_ms, uint64_t t1_ms, double rate_bpms);
  void FinalizeBucketAt (uint64_t bucketEndMs);

  void PredictAndWriteIfReady (uint64_t nextRowStartMs);
  
  // 新增：在每个 tick 的开头应用预测得到的 CWND
  void ApplyPredictedCwndIfReady ();
  
  void ApplyPredictedCwndIfPredGeObs ();

  void OnPredCollectEnd ();

  void WritePcHeaderIfNeeded ();

private:
  TypeId m_algorithmType{TcpWestwoodPlusCustom::GetTypeId()};
  Ptr<TcpCongestionOps> m_algorithm;
  ExperimentData m_data;
  Address  m_peerAddress;
  uint16_t m_peerPort;
  uint32_t m_packetSize;
  Time     m_tickInterval;

  bool        m_enableQosCsv;
  std::string m_qosCsvName;

  bool        m_enablePred;
  
  bool        m_enableCwndControl; // 是否把预测/修正后的 CWND 写回 TCP 内核
  std::string m_cwndTargetMode;
  
  uint32_t    m_ccType; // Congestion control workflow selector (1 or 2)
  
  uint32_t    m_predWindow;
  uint32_t    m_predVarOrder;
  double      m_predExpAlpha;
  double      m_predQuantile;
  uint32_t    m_predWarmupDrop;
  uint32_t    m_predTrainHorizon;
  double      m_rttLimitMs;
  double      m_rttUpperFactor;   
  double      m_rttLowerFactor;   
  std::string m_predCsvName;
  std::string m_pcCsvName;

  Ptr<ChannelModule>  m_channel;
  Ptr<PredCorrectApp> m_corrector;

  Ptr<Socket>        m_socket;
  Ptr<TcpSocketBase> m_tcp;
  EventId            m_tickEv;
  bool               m_connected;

  double   m_latestRttMs;
  uint32_t m_latestCwndBytes;

  uint64_t m_totalTxBytes;
  uint64_t m_txBytesAtLastEvent;
  uint64_t m_lastEventMs;
  double   m_lastRateBpms;

  uint64_t m_currBucketStartMs;
  double   m_currBucketBytes;

  Ptr<PacketSink> m_sink;
  uint64_t        m_sinkRxLastBytes;
  bool            m_sinkHasBaseline;

  double   m_rowRttMs;
  double   m_rowSendBpms;
  double   m_rowTcpBpms;
  double   m_rowGoodputBpms;
  double   m_rowBwBpms;
  double   m_rowChFreeBpms;
  double   m_rowCwndB;
  
  uint32_t           m_rttMinWindow;   // WindowminRTT: RTT 历史窗口行数，0 = 不启用
  std::deque<double> m_rttHistory;     // 最近 m_rttMinWindow 个 RTT 观测值
  double             m_rttMinMs;       // 当前窗口内的最小 RTT，用于 RTT_min 输出
  
  uint32_t           m_cwndLimitWindow;  // 窗口长度（行数），由 test-stand.cc 设置
  std::deque<double> m_cwndHistory;      // 最近 m_cwndLimitWindow 个 CWND 观测值
  double             m_cwndLimitB;       // 当前窗口内的最大 CWND(B)
  
  
  bool   m_evarSessionActive;   // 当前是否处于“EVAR 已经接管 CWND”的阶段
  bool   m_evarSessionPending;  // 已找到第一个满足 CWND 限制的预测值，等待下一桶开始时应用
  bool   m_evarMonitoring;      // 检测到 NewReno 掉窗后，处于“只监测预测值、不改 CWND”的阶段
  
  bool   m_enableEmergencyWriteback; // 是否启用“紧急事件触发写回”
  bool   m_emergencyInThisProcess;  // 本次预测窗口内是否观测到拥塞证据（CongState/ssthresh）
  bool   m_dropInThisProcess;       // 本次预测窗口内是否发生掉窗（用于 fin_rb 特殊构造）
  bool   m_forceEvarActive;         // 紧急触发后，强制后续 tick 走 EVAR active 流程
  
  uint32_t m_predRbEmergencyPhase; // pred_rb emergency delay: 0=normal,1=skip-next-tick,2=force-pred-next-tick
  
  bool   m_hasPrevRowCwnd;      // 是否已有上一桶的 CWND，用于检测掉窗
  double m_prevRowCwndB;        // 上一桶的 CWND 观测值(B)
  double m_deferredCwndB;       // 第一个满足限制的预测 CWND(B)，在下一桶开始时写回



  std::ofstream m_qosCsv;


  CwndPredictor* m_predRB;

  std::ofstream m_predCsv;
  std::ofstream m_pcCsv;
  bool          m_pcHeaderWritten;

  bool     m_predCollectActive;
  uint64_t m_predProcessIndex;
  uint32_t m_predAckCount;
  EventId  m_predCollectEv;

  bool     m_predRowPending;
  uint64_t m_predOutTimeMs;
  double   m_predOutRtt;
  uint32_t m_predOutPRtt;
  double   m_predOutBwRef;
  double   m_predOutCwndPredB;
  double   m_predOutBwEvar;
  uint32_t m_predOutPBand;
  double   m_predOutCwndEB;
  double   m_predOutTimePredMs;
  
  double   m_predOutRttMin;            // 本次 process 使用的 RTT_min
  double   m_predOutCwndBeMinRtt;      // 本次 process 的 CWND_BEminRTT(B)

  uint64_t m_rowIndex;
};

} // namespace ns3

#endif // TCP_AGENT_APP_H
