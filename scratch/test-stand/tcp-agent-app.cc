// Event log revision: min RTT follows the local minimum-smoothed-RTT definition.
#include "tcp-agent-app.h"
#include "pred-correct-app.h"

#include "ns3/tcp-socket-factory.h"
#include "ns3/tcp-socket-base.h"
#include "ns3/inet-socket-address.h"
#include "ns3/simulator.h"
#include "ns3/uinteger.h"
#include "ns3/double.h"
#include "ns3/string.h"
#include "ns3/boolean.h"
#include "ns3/pointer.h"
#include "ns3/log.h"
#include "ns3/packet.h"

#include <iomanip>
#include <algorithm>
#include <cmath>
#include <limits>
#include <chrono>

#include "tcp-agent-tag.h"

namespace ns3 {

NS_LOG_COMPONENT_DEFINE ("TcpAgentApp");
NS_OBJECT_ENSURE_REGISTERED (TcpAgentApp);

TypeId
TcpAgentApp::GetTypeId (void)
{
  static TypeId tid = TypeId ("ns3::TcpAgentApp")
    .SetParent<Application> ()
    .SetGroupName ("Applications")
    .AddConstructor<TcpAgentApp> ()

    .AddAttribute ("PeerAddress", "Remote address (server).",
                   AddressValue (),
                   MakeAddressAccessor (&TcpAgentApp::m_peerAddress),
                   MakeAddressChecker ())
    .AddAttribute ("PeerPort", "Remote port.",
                   UintegerValue (5000),
                   MakeUintegerAccessor (&TcpAgentApp::m_peerPort),
                   MakeUintegerChecker<uint16_t> (1))
    .AddAttribute ("PacketSize", "Application packet size.",
                   UintegerValue (1000),
                   MakeUintegerAccessor (&TcpAgentApp::m_packetSize),
                   MakeUintegerChecker<uint32_t> (1))

    .AddAttribute ("TickInterval", "QoS sampling interval.",
                   TimeValue (MilliSeconds (30)),
                   MakeTimeAccessor (&TcpAgentApp::m_tickInterval),
                   MakeTimeChecker ())

    .AddAttribute ("EnableQosCsv", "Enable QoS.csv output",
                   BooleanValue (true),
                   MakeBooleanAccessor (&TcpAgentApp::m_enableQosCsv),
                   MakeBooleanChecker ())
    
    .AddAttribute ("EnableCwndControl",
                   "Apply predicted CWND back to TCP socket",
                   BooleanValue (false),
                   MakeBooleanAccessor (&TcpAgentApp::m_enableCwndControl),
                   MakeBooleanChecker ())

    .AddAttribute ("CwndTargetMode",
                   "CWND target mode string (none/pred_rb/fin_rb/...)",
                   StringValue ("none"),
                   MakeStringAccessor (&TcpAgentApp::m_cwndTargetMode),
                   MakeStringChecker ())
    
    
    .AddAttribute ("EnableEmergencyWriteback",
                   "If CongState/ssthresh changes during prediction window, write CWND_fin_RB back immediately and force EVAR active",
                   BooleanValue (true),
                   MakeBooleanAccessor (&TcpAgentApp::m_enableEmergencyWriteback),
                   MakeBooleanChecker ())
    
    .AddAttribute ("CwndLimitWindow",
                   "Number of recent QoS rows used to compute CWND limit; 0 = disable",
                   UintegerValue (2000),
                   MakeUintegerAccessor (&TcpAgentApp::m_cwndLimitWindow),
                   MakeUintegerChecker<uint32_t> (0))  // 允许 0
    
    .AddAttribute ("CCtype",
               "Congestion control workflow selector: "
               "1=legacy(drop-triggered EVAR session), "
               "2=compare(pred>=obs) then apply",
               UintegerValue (1),
               MakeUintegerAccessor (&TcpAgentApp::m_ccType),
               MakeUintegerChecker<uint32_t> (1, 2))
    
    .AddAttribute ("RttMinWindow",
                   "Number of recent QoS rows used to compute RTT_min; 0 = disable",
                   UintegerValue (0),
                   MakeUintegerAccessor (&TcpAgentApp::m_rttMinWindow),
                   MakeUintegerChecker<uint32_t> (0))
    
    
    .AddAttribute ("QosCsvName", "QoS CSV filename",
                   StringValue ("QoS.csv"),
                   MakeStringAccessor (&TcpAgentApp::m_qosCsvName),
                   MakeStringChecker ())

    .AddAttribute ("EnablePred", "Enable prediction (QoS-P / QoS-PC)",
                   BooleanValue (true),
                   MakeBooleanAccessor (&TcpAgentApp::m_enablePred),
                   MakeBooleanChecker ())

    .AddAttribute ("PredWindow", "Prediction window W (rows)",
                   UintegerValue (5000),
                   MakeUintegerAccessor (&TcpAgentApp::m_predWindow),
                   MakeUintegerChecker<uint32_t> (10))

    .AddAttribute ("PredAROrder", "VAR(p) order",
                   UintegerValue (4),
                   MakeUintegerAccessor (&TcpAgentApp::m_predVarOrder),
                   MakeUintegerChecker<uint32_t> (1))

    .AddAttribute ("PredExpAlpha", "Exponential weight alpha in (0,1]",
                   DoubleValue (0.8),
                   MakeDoubleAccessor (&TcpAgentApp::m_predExpAlpha),
                   MakeDoubleChecker<double> (0.0, 1.0))

    .AddAttribute ("PredQuantile", "Reference bandwidth quantile (0,1)",
                   DoubleValue (0.97),
                   MakeDoubleAccessor (&TcpAgentApp::m_predQuantile),
                   MakeDoubleChecker<double> (0.0, 1.0))

    .AddAttribute ("PredWarmupDrop", "Number of initial rows to drop before feeding predictor",
                   UintegerValue (100),
                   MakeUintegerAccessor (&TcpAgentApp::m_predWarmupDrop),
                   MakeUintegerChecker<uint32_t> (0))

    .AddAttribute ("PredTrainHorizon", "Training horizon H (0 = use full history)",
                   UintegerValue (1),
                   MakeUintegerAccessor (&TcpAgentApp::m_predTrainHorizon),
                   MakeUintegerChecker<uint32_t> (0))
    
    .AddAttribute ("RttLimit", "Base RTT limit (ms) for prediction sanity check",
                   DoubleValue (10.0),
                   MakeDoubleAccessor (&TcpAgentApp::m_rttLimitMs),
                   MakeDoubleChecker<double> (0.0))
    
    .AddAttribute ("RttUpperFactor",
                   "Upper multiplier of RttLimit for prediction sanity check",
                   DoubleValue (3.5),
                   MakeDoubleAccessor (&TcpAgentApp::m_rttUpperFactor),
                   MakeDoubleChecker<double> (0.0))

    .AddAttribute ("RttLowerFactor",
                   "Lower multiplier of RttLimit for prediction sanity check",
                   DoubleValue (1.95),
                   MakeDoubleAccessor (&TcpAgentApp::m_rttLowerFactor),
                   MakeDoubleChecker<double> (0.0))
    

    .AddAttribute ("PredCsvName", "QoS-P CSV filename",
                   StringValue ("QoS-P.csv"),
                   MakeStringAccessor (&TcpAgentApp::m_predCsvName),
                   MakeStringChecker ())

    .AddAttribute ("PcCsvName", "QoS-PC CSV filename",
                   StringValue ("QoS-PC.csv"),
                   MakeStringAccessor (&TcpAgentApp::m_pcCsvName),
                   MakeStringChecker ())

    .AddAttribute ("Channel", "Shared ChannelModule",
                   PointerValue (),
                   MakePointerAccessor (&TcpAgentApp::m_channel),
                   MakePointerChecker<ChannelModule> ())
    ;
  return tid;
}

TcpAgentApp::TcpAgentApp ()
  : m_peerPort (0),
    m_packetSize (1000),
    m_enableQosCsv (true),
    m_enablePred (true),
    m_enableCwndControl (false),
    m_cwndTargetMode ("none"),
    m_ccType (1),
    m_predWindow (5000),
    m_predVarOrder (4),
    m_predExpAlpha (0.8),
    m_predQuantile (0.97),
    m_predWarmupDrop (100),
    m_predTrainHorizon (1),
    m_rttLimitMs (10.0),
    m_rttUpperFactor (3.5),
    m_rttLowerFactor (1.95),
    m_socket (nullptr),
    m_tcp (nullptr),
    m_connected (false),
    m_latestRttMs (0.0),
    m_latestCwndBytes (0),
    m_totalTxBytes (0),
    m_txBytesAtLastEvent (0),
    m_lastEventMs (0),
    m_lastRateBpms (0.0),
    m_currBucketStartMs (0),
    m_currBucketBytes (0.0),
    m_sink (nullptr),
    m_sinkRxLastBytes (0),
    m_sinkHasBaseline (false),
    m_rowRttMs (0.0),
    m_rowSendBpms (0.0),
    m_rowTcpBpms (0.0),
    m_rowGoodputBpms (0.0),
    m_rowBwBpms (0.0),
    m_rowChFreeBpms (0.0),
    m_rowCwndB (0.0),
    m_rttMinWindow (0),
    m_rttHistory (),
    m_rttMinMs (0.0),
    m_cwndLimitWindow (2000),
    m_cwndHistory (),
    m_cwndLimitB (0.0),
    m_evarSessionActive (false),
    m_evarSessionPending (false),
    m_evarMonitoring (false),
    m_enableEmergencyWriteback (true),
    m_emergencyInThisProcess (false),
    m_dropInThisProcess (false),
    m_forceEvarActive (false),
    m_predRbEmergencyPhase (0),
    m_hasPrevRowCwnd (false),
    m_prevRowCwndB (0.0),
    m_deferredCwndB (0.0),
    m_predRB (nullptr),
    m_pcHeaderWritten (false),
    m_predCollectActive (false),
    m_predProcessIndex (0),
    m_predAckCount (0),
    m_predRowPending (false),
    m_predOutTimeMs (0),
    m_predOutRtt (0.0),
    m_predOutPRtt (0),
    m_predOutBwRef (0.0),
    m_predOutCwndPredB (0.0),
    m_predOutBwEvar (0.0),
    m_predOutPBand (0),
    m_predOutCwndEB (0.0),
    m_predOutTimePredMs (0.0),
    m_predOutRttMin (0.0),
    m_predOutCwndBeMinRtt (0.0),
    m_rowIndex (0)
{
}

TcpAgentApp::~TcpAgentApp ()
{
  if (m_predRB)
    {
      delete m_predRB;
      m_predRB = nullptr;
    }
}

void
TcpAgentApp::SetSink (Ptr<PacketSink> sink)
{
  m_sink            = sink;
  m_sinkRxLastBytes = 0;
  m_sinkHasBaseline = false;
}

void
TcpAgentApp::SetCorrector (Ptr<PredCorrectApp> corr)
{
  m_corrector = corr;
}

void
TcpAgentApp::StartApplication ()
{
  NS_LOG_FUNCTION (this);

  if (!m_socket)
    {
      m_socket = Socket::CreateSocket (GetNode (), TcpSocketFactory::GetTypeId ());
      m_tcp    = m_socket->GetObject<TcpSocketBase> ();
      NS_ABORT_MSG_IF (!m_tcp, "TcpAgentApp requires TcpSocketBase");

      ObjectFactory factory; factory.SetTypeId(m_algorithmType);
      m_algorithm=factory.Create<TcpCongestionOps>();
      m_tcp->SetCongestionControlAlgorithm(m_algorithm);
      m_tcp->SetExternalCwndControl(false);
      m_data.Open(m_qosCsvName);
      m_data.Attach(m_tcp,m_algorithm);
      std::cout << "target_typeid=" << m_algorithm->GetInstanceTypeId().GetName() << " external_cwnd_control=0\n";
      InetSocketAddress remote (Ipv4Address::ConvertFrom (m_peerAddress), m_peerPort);
      m_socket->Connect (remote);

      m_socket->SetSendCallback (
        MakeCallback (&TcpAgentApp::OnCanSend, this));

      m_tcp->TraceConnectWithoutContext (
        "RTT", MakeCallback (&TcpAgentApp::RttTracer, this));
      m_tcp->TraceConnectWithoutContext (
        "CongestionWindow", MakeCallback (&TcpAgentApp::CwndTracer, this));
      
      const bool okCongState = m_tcp->TraceConnectWithoutContext (
        "CongState", MakeCallback (&TcpAgentApp::CongStateTracer, this));
      if (!okCongState)
        {
          // 兼容不同 ns-3 版本的 trace source 命名
          (void) m_tcp->TraceConnectWithoutContext (
            "CongestionState", MakeCallback (&TcpAgentApp::CongStateTracer, this));
        }
      (void) m_tcp->TraceConnectWithoutContext (
        "SlowStartThreshold", MakeCallback (&TcpAgentApp::SsThreshTracer, this));

      m_tcp->TraceConnectWithoutContext (
        "Tx", MakeCallback (&TcpAgentApp::TxTracer, this));
      m_tcp->TraceConnectWithoutContext (
        "Rx", MakeCallback (&TcpAgentApp::RxTracer, this));
    }

  m_connected = true;

  if (m_enableQosCsv)
    {
      m_qosCsv.open (m_qosCsvName.c_str (), std::ios::out);
      m_qosCsv << "Time(ms),"
               << "CWND(B),RTT(ms),Send Speed(Bpms),"
               << "Bandwidth_TCP Agent(Bpms),"
               << "Goodput_Sink(Bpms),"
               << "lost_agent,"
               << "Bandwidth_Channel(Bpms),"
               << "Bandwidth_idle Channel(Bpms),CWNDlimit(B)\n";
    }

  if (m_enablePred)
    {
      if (m_predRB)
        {
          delete m_predRB;
          m_predRB = nullptr;
        }

      m_predRB = new CwndPredictor ();
      m_predRB->SetWindowSize   (m_predWindow);
      m_predRB->SetVarOrder     (m_predVarOrder);
      m_predRB->SetExpAlpha     (m_predExpAlpha);
      m_predRB->SetQuantile     (m_predQuantile);
      m_predRB->SetTrainHorizon (m_predTrainHorizon);

      m_predCsv.open (m_predCsvName.c_str (), std::ios::out);

      m_predCsv << "Time(ms),"
                << "RTT_pred(ms),P_RTT,"
                << "RTT_min(ms),"
                << "Bandwidth_RB(Bpms),CWND_pred_RB(B),"
                << "Bandwidth_E(Bpms),P_B,CWND_E(B),"
                << "CWND_BEminRTT(B),"
                << "time_pred(ms),receive_packet\n";

      m_pcCsv.open (m_pcCsvName.c_str (), std::ios::out);
      m_pcHeaderWritten = false;
    }

  m_totalTxBytes       = 0;
  m_txBytesAtLastEvent = 0;
  m_currBucketStartMs  = Simulator::Now ().GetMilliSeconds ();
  m_currBucketBytes    = 0.0;
  m_lastEventMs        = m_currBucketStartMs;
  m_lastRateBpms       = 0.0;

  m_predCollectActive = false;
  m_predRowPending    = false;
  m_predProcessIndex  = 0;
  m_predAckCount      = 0;
  m_rowIndex          = 0;

  m_tickEv = Simulator::Schedule (m_tickInterval,
                                  &TcpAgentApp::OnTick, this);
  Simulator::ScheduleNow (&TcpAgentApp::TrySendBurst, this);
}

void
TcpAgentApp::StopApplication ()
{
  NS_LOG_FUNCTION (this);

  m_connected = false;
  m_data.Sample(m_sink ? m_sink->GetTotalRx() : 0);
  m_data.Close();
  std::cout<<"connection_port="<<m_peerPort<<" accepted_bytes="<<m_acceptedBytes
           <<" sink_received_bytes_at_stop="<<(m_sink?m_sink->GetTotalRx():0)<<"\n";
  if (auto c=DynamicCast<TcpWestwoodPlusCustom>(m_algorithm)) c->CancelMeasurement();

  if (m_tickEv.IsPending ()) m_tickEv.Cancel ();
  if (m_predCollectEv.IsPending ()) m_predCollectEv.Cancel ();

  if (m_socket)
    {
      m_socket->Close ();
      m_socket = nullptr;
    }

  if (m_qosCsv.is_open ())
    {
      m_qosCsv.close ();
    }

  if (m_predCsv.is_open ())
    {
      m_predCsv.close ();
    }

  if (m_pcCsv.is_open ())
    {
      m_pcCsv.close ();
    }
}

void
TcpAgentApp::TrySendBurst ()
{
  if (!m_connected || !m_socket) return;

  while (m_socket->GetTxAvailable () >= m_packetSize)
    {
      if(m_finiteBytes && m_acceptedBytes>=m_finiteBytes)return;
      uint32_t size=m_finiteBytes?std::min<uint64_t>(m_packetSize,m_finiteBytes-m_acceptedBytes):m_packetSize;
      Ptr<Packet> pkt = Create<Packet> (size);

      TcpAgentTag tag;
      pkt->AddPacketTag (tag);

      int sent = m_socket->Send (pkt);
      if (sent <= 0) break;
      m_acceptedBytes+=sent;
    }
}

void
TcpAgentApp::OnCanSend (Ptr<Socket> /*s*/, uint32_t /*txSpace*/)
{
  TrySendBurst ();
}

void
TcpAgentApp::DoNothing () {}

void
TcpAgentApp::RttTracer (Time /*oldRtt*/, Time newRtt)
{
  m_latestRttMs = newRtt.GetSeconds () * 1000.0;
}

void
TcpAgentApp::CwndTracer (uint32_t /*oldCwnd*/, uint32_t newCwnd)
{
  m_latestCwndBytes = newCwnd;
}

void
TcpAgentApp::CongStateTracer (TcpSocketState::TcpCongState_t /*oldState*/,
                              TcpSocketState::TcpCongState_t newState)
{
  if (!m_enableEmergencyWriteback) return;
  if (!m_predCollectActive) return;
  if (newState != TcpSocketState::CA_OPEN)
    {
      m_emergencyInThisProcess = true;
      m_dropInThisProcess      = true;
    }
}

void
TcpAgentApp::SsThreshTracer (uint32_t oldSsThresh, uint32_t newSsThresh)
{
  if (!m_enableEmergencyWriteback) return;
  if (!m_predCollectActive) return;
  if (newSsThresh < oldSsThresh)
    {
      m_emergencyInThisProcess = true;
      m_dropInThisProcess      = true;
    }
}

void
TcpAgentApp::TxTracer (Ptr<const Packet> p,
                       const TcpHeader& /*h*/,
                       Ptr<const TcpSocketBase> /*s*/)
{
  const uint64_t tNow = Simulator::Now ().GetMilliSeconds ();
  m_totalTxBytes += p->GetSize ();

  if (tNow >= m_lastEventMs)
    {
      const uint64_t dB = (m_totalTxBytes >= m_txBytesAtLastEvent)
                            ? (m_totalTxBytes - m_txBytesAtLastEvent)
                            : 0;
      const uint64_t dT = (tNow - m_lastEventMs);
      if (dT > 0)
        {
          const double rate = static_cast<double> (dB) /
                              static_cast<double> (dT);
          IntegrateSegment (m_lastEventMs, tNow, rate);
          m_lastEventMs        = tNow;
          m_txBytesAtLastEvent = m_totalTxBytes;
          m_lastRateBpms       = rate;
        }
    }
}

void
TcpAgentApp::RxTracer (Ptr<const Packet> /*p*/,
                       const TcpHeader& h,
                       Ptr<const TcpSocketBase> /*s*/)
{
  if (!m_enablePred) return;
  if ((h.GetFlags () & TcpHeader::ACK) == 0) return;

  if (m_predCollectActive)
    {
      ++m_predAckCount;

      const double tAckMs =
        static_cast<double> (Simulator::Now ().GetNanoSeconds ()) / 1e6; // ns->ms

      if (m_pcCsv.is_open ())
        {
          WritePcHeaderIfNeeded ();
          m_pcCsv << m_predProcessIndex << ","
                  << std::setprecision (9) << tAckMs << ","
                  << std::setprecision (6) << m_latestRttMs
                  << "\n";
        }

      if (m_corrector)
        {
          m_corrector->OnAck (m_predProcessIndex, tAckMs, m_latestRttMs);
        }
    }
}

void
TcpAgentApp::IntegrateSegment (uint64_t t0_ms,
                               uint64_t t1_ms,
                               double   rate_bpms)
{
  if (t1_ms <= t0_ms) return;

  const uint64_t bucketEnd =
    m_currBucketStartMs + m_tickInterval.GetMilliSeconds ();

  if (t1_ms <= bucketEnd)
    {
      m_currBucketBytes += rate_bpms *
                           static_cast<double> (t1_ms - t0_ms);
    }
  else
    {
      const uint64_t segInCurr = bucketEnd - t0_ms;
      m_currBucketBytes += rate_bpms *
                           static_cast<double> (segInCurr);
    }
}

void
TcpAgentApp::FinalizeBucketAt (uint64_t bucketEndMs)
{
  if (bucketEndMs > m_lastEventMs)
    {
      const uint64_t dT = bucketEndMs - m_lastEventMs;
      m_currBucketBytes += m_lastRateBpms *
                           static_cast<double> (dT);
      m_lastEventMs = bucketEndMs;
    }

  // 当前 bucket 的 RTT / CWND 观测值
  m_rowRttMs = m_latestRttMs;
  m_rowCwndB = static_cast<double> (m_latestCwndBytes);

  // ---- 更新 RTT 历史，计算 RTT_min ----
  if (m_rttMinWindow > 0)
    {
      m_rttHistory.push_back (m_rowRttMs);
      while (m_rttHistory.size () > m_rttMinWindow)
        {
          m_rttHistory.pop_front ();
        }

      double curMin = std::numeric_limits<double>::infinity ();
      for (double v : m_rttHistory)
        {
          if (v < curMin)
            {
              curMin = v;
            }
        }
      if (std::isfinite (curMin) && curMin > 0.0)
        {
          m_rttMinMs = curMin;
        }
      else
        {
          // 兜底：窗口里没有有效值时，用当前 RTT
          m_rttMinMs = m_rowRttMs;
        }
    }
  else
    {
      // 未启用 RTT_min 窗口时，直接用当前 RTT
      m_rttMinMs = m_rowRttMs;
    }
  
  
  // ---- 更新 CWND 历史，计算 CWNDlimit ----
  if (m_cwndLimitWindow > 0)
    {
      m_cwndHistory.push_back (m_rowCwndB);
      while (m_cwndHistory.size () > m_cwndLimitWindow)
        {
          m_cwndHistory.pop_front ();
        }

      double maxCwnd = 0.0;
      for (double v : m_cwndHistory)
        {
          if (v > maxCwnd)
            {
              maxCwnd = v;
            }
        }
      m_cwndLimitB = maxCwnd;
    }
  else
    {
      m_cwndLimitB = 0.0; // 0 表示不启用限幅
    }

  // ---- 基于观测 CWND 检测 NewReno 掉窗，并决定是否进入“监测阶段” ----
  if (m_hasPrevRowCwnd)
    {
      // 只有在启用 CWND 控制，且当前不在 EVAR 控制/等待/监测阶段时，
      // 才把下降视为 NewReno 的“第一次掉窗”事件
      if (m_enableCwndControl &&
          !m_evarSessionActive &&
          !m_evarSessionPending &&
          !m_evarMonitoring)
        {
          // 如果本桶 CWND 明显小于上一桶，认为 NewReno 发生了掉窗
          if (m_rowCwndB + 1e-9 < m_prevRowCwndB)
            {
              // 观测到 CWND 开始下降：开启 EVAR 监测阶段（先只观察预测值）
              m_evarMonitoring = true;
              m_deferredCwndB  = 0.0;
            }
        }
    }
  m_prevRowCwndB   = m_rowCwndB;
  m_hasPrevRowCwnd = true;

  // ---- 计算 SendSpeed / 链路利用率 / 空闲带宽，并写 QoS 行 ----
  const double tickMs =
    static_cast<double> (m_tickInterval.GetMilliSeconds ());

  m_rowSendBpms = (tickMs > 0.0)
                    ? (m_currBucketBytes / tickMs)
                    : 0.0;
   m_rowGoodputBpms = 0.0;
   if (m_sink && tickMs > 0.0)
     {
       const uint64_t rxNow = m_sink->GetTotalRx ();
       if (!m_sinkHasBaseline)
         {
           // 第一次建立基线：不输出突变值
           m_sinkRxLastBytes  = rxNow;
           m_sinkHasBaseline  = true;
           m_rowGoodputBpms   = 0.0;
         }
       else
         {
           const uint64_t dRx = rxNow - m_sinkRxLastBytes;
           m_sinkRxLastBytes  = rxNow;
           m_rowGoodputBpms   = static_cast<double> (dRx) / tickMs;
         }
     }
 

  double linkUsed = 0.0;
  double capBpms  = 0.0;
  m_rowTcpBpms    = 0.0;
  
  double lostAgent = 0.0;

  if (m_channel)
    {
      capBpms      = m_channel->GetCapacityBpms ();
      linkUsed     = m_channel->EndBucketAndGetUsageBpms (tickMs);
      m_rowTcpBpms = m_channel->GetTcpAgentUsageBpms ();
      
      lostAgent = m_channel->GetTcpAgentLossRate ();
    }

  m_rowBwBpms     = linkUsed;
  m_rowChFreeBpms = std::max (0.0, capBpms - linkUsed);

  if (m_enableQosCsv && m_qosCsv.is_open ())
    {
      const uint64_t rowTimeMs = bucketEndMs;
      m_qosCsv << rowTimeMs << ","
               << static_cast<uint64_t> (m_rowCwndB) << ","
               << std::fixed << std::setprecision (3) << m_rowRttMs << ","
               << std::fixed << std::setprecision (6) << m_rowSendBpms << ","
               << std::fixed << std::setprecision (6) << m_rowTcpBpms << ","
               << std::fixed << std::setprecision (6) << m_rowGoodputBpms << ","
               << std::fixed << std::setprecision (6) << lostAgent << ","
               << std::fixed << std::setprecision (6) << m_rowBwBpms << ","
               << std::fixed << std::setprecision (6) << m_rowChFreeBpms << ","
               << static_cast<uint64_t> (m_cwndLimitB)
               << "\n";
    }

  m_currBucketStartMs = bucketEndMs;
  m_currBucketBytes   = 0.0;
}



void
TcpAgentApp::ApplyPredictedCwndIfReady ()
{
  // 只有启用了预测并且有 TCP 套接字和修正模块时才尝试
  if (!m_enablePred) return;
  if (!m_tcp)        return;
  if (!m_corrector)  return;

  // 当 cwndTargetMode = "none" 时，m_enableCwndControl 为 false，不允许改真实 CWND
  if (!m_enableCwndControl) return; // 双保险
  
  
// 1) 如果有“待应用”的 CWND（在上一 tick 里已经选好），优先在本 tick 写回
  if (m_evarSessionPending)
  {
    double cwndB = m_deferredCwndB;

    // 理论上 m_deferredCwndB 只会在监测阶段被写入一个 >0 的有限值
    if (!std::isfinite (cwndB) || cwndB <= 0.0)
      {
        // 出现这种情况说明状态机有问题，直接取消本轮 EVAR 会话
        m_evarSessionPending = false;
        m_evarSessionActive  = false;
        m_evarMonitoring     = false;
        m_forceEvarActive   = false;
        m_deferredCwndB      = 0.0;
        return;
      }

    // 再做一次限幅保护，防止窗口期间 CWNDlimit 发生变化
    if (m_cwndLimitWindow > 0 && m_cwndLimitB > 0.0 && cwndB > m_cwndLimitB)
      {
        cwndB = m_cwndLimitB;
      }

    uint64_t val = static_cast<uint64_t> (cwndB);
    if (val == 0)
      {
        val = 1; // 避免 cwnd 变成 0
      }
    if (val > std::numeric_limits<uint32_t>::max ())
      {
        val = std::numeric_limits<uint32_t>::max ();
      }
    uint32_t cwndBytes = static_cast<uint32_t> (val);

    // 真正把“第一个满足限制的预测值”写回到 TCP
    NS_ABORT_MSG_IF(!m_enableCwndControl || !m_enablePred, "External CWND write in pure TCP mode");
      m_tcp->SetCwndBytes (cwndBytes);

    // 从这一刻开始，认为 EVAR 已经正式接管 CWND
    m_evarSessionActive  = true;
    m_evarSessionPending = false;
    m_deferredCwndB      = 0.0;
    return;
  }


  

  

  // 2) EVAR 已经在接管 CWND：每个 tick 使用最新预测值（只要不过 CWNDlimit）
  if (m_evarSessionActive)
    {
      double cwndTargetB = 0.0;
      if (!m_corrector->PopCwndTarget (cwndTargetB))
        {
          // 没有新的 CWND 目标，本次 tick 不做覆盖，保持当前 cwnd
          return;
        }

      // 基本健壮性检查
      if (!std::isfinite (cwndTargetB) || cwndTargetB <= 0.0)
        {
          return;
        }

      // 如果启用了限幅窗口：一旦预测值超过历史最大 CWND，就结束本轮 EVAR 会话
      if (m_cwndLimitWindow > 0 && m_cwndLimitB > 0.0)
        {
          if (cwndTargetB > m_cwndLimitB)
            {
              m_evarSessionActive  = false;
              m_evarMonitoring     = false;
              m_forceEvarActive    = false;
              m_deferredCwndB      = 0.0;
              return;
            }
        }

      uint64_t val = static_cast<uint64_t> (cwndTargetB);
      if (val == 0)
        {
          val = 1;
        }
      if (val > std::numeric_limits<uint32_t>::max ())
        {
          val = std::numeric_limits<uint32_t>::max ();
        }
      uint32_t cwndBytes = static_cast<uint32_t> (val);

      NS_ABORT_MSG_IF(!m_enableCwndControl || !m_enablePred, "External CWND write in pure TCP mode");
      m_tcp->SetCwndBytes (cwndBytes);
      return;
    }

  // 3) 监测阶段：NewReno 已经掉窗，但还没找到合适的 EVAR 预测值
  if (m_evarMonitoring)
    {
      double cwndTargetB = 0.0;
      if (!m_corrector->PopCwndTarget (cwndTargetB))
        {
          // 还没有新的预测值，继续等待
          return;
        }

      if (!std::isfinite (cwndTargetB) || cwndTargetB <= 0.0)
        {
          return;
        }

      // 如果启用了 CWNDlimit，则只接受第一个“没有超过历史最大值”的预测结果
      if (m_cwndLimitWindow > 0 && m_cwndLimitB > 0.0)
        {
          if (cwndTargetB > m_cwndLimitB)
            {
              // 预测值仍然“过头”，继续监测后续预测
              return;
            }
        }

      // 找到了第一个不超过 CWND 限制的预测值：记录下来，并在下一 tick 应用
      m_deferredCwndB      = cwndTargetB;
      m_evarSessionPending = true;   // 下一桶开始时把 CWND 改成这个值
      m_evarMonitoring     = false;
      return;
    }

  // 4) 既没有在 EVAR 控制阶段，也没有在监测阶段、且没有待应用的值：不消耗预测结果
  return;
}

void
TcpAgentApp::ApplyPredictedCwndIfPredGeObs ()
{
  if (!m_enablePred) return;
  if (!m_tcp)        return;
  if (!m_corrector)  return;

  // cwndTargetMode="none" 时不会允许写回
  if (!m_enableCwndControl) return;

  // 取出上一 tick 产生的 CWND 目标（由 PredCorrectApp 在 OnProcessEnd 设置）
  double predB = 0.0;
  if (!m_corrector->PopCwndTarget (predB))
    {
      return;
    }

  if (!std::isfinite (predB) || predB <= 0.0)
    {
      return;
    }

  const double obsB = m_rowCwndB; // FinalizeBucketAt 已算好的上一桶观测 CWND
  if (std::isfinite (obsB) && predB + 1e-9 < obsB)
    {
      // pred < obs：丢弃预测值，不修改真实 cwnd
      return;
    }

  // pred >= obs：写回预测值为真实 cwnd
  uint64_t val = static_cast<uint64_t> (predB);
  if (val == 0) val = 1;
  if (val > std::numeric_limits<uint32_t>::max ())
    {
      val = std::numeric_limits<uint32_t>::max ();
    }
  NS_ABORT_MSG_IF(!m_enableCwndControl || !m_enablePred, "External CWND write in pure TCP mode");
      m_tcp->SetCwndBytes (static_cast<uint32_t> (val));
}


void
TcpAgentApp::PredictAndWriteIfReady (uint64_t nextRowStartMs)
{
  if (!m_enablePred || !m_predRB) return;

  if (m_predWarmupDrop > 0)
    {
      --m_predWarmupDrop;
      return;
    }

  const uint64_t rowTimeMs = nextRowStartMs;

  m_predRB->Push (QoSRow { rowTimeMs, m_rowRttMs, m_rowTcpBpms });

  if (!m_predRB->Ready ())
    {
      return;
    }

  if (m_predCollectActive)
    {
      OnPredCollectEnd ();
    }

  using Clock = std::chrono::steady_clock;
  const auto t0 = Clock::now ();

  double rttPredMs = 0.0;
  double bwRefBpms = 0.0;
  double bwEBpms   = 0.0;

  bool ok = m_predRB->PredictNext (rttPredMs, bwRefBpms, bwEBpms);
  
  bool okRange = ok;
  if (okRange)
    {
      const double hi = m_rttUpperFactor * m_rttLimitMs;
      const double lo = m_rttLowerFactor * m_rttLimitMs;

      if (rttPredMs > hi || rttPredMs < lo)
        {
          okRange   = false;
          rttPredMs = m_rowRttMs;
          bwRefBpms = m_rowTcpBpms;
          bwEBpms   = m_rowTcpBpms;
        }
    }
  bool okFinal = ok && okRange;
    
  uint32_t pRtt = okFinal ? 1u : 0u;
  uint32_t pB   = okFinal ? 1u : 0u;

  const double cwndPredRbB = rttPredMs * bwRefBpms;
  const double cwndEB      = rttPredMs * bwEBpms;

  // 使用 RTT_min 计算新的 CWND_BEminRTT(B)
  double rttMinUsed = m_rttMinMs;
  if (!std::isfinite (rttMinUsed) || rttMinUsed <= 0.0)
    {
      // 兜底：窗口里没有有效值时，退回当前 RTT
      rttMinUsed = m_rowRttMs;
    }
  const double cwndBeMinRttB = bwEBpms * rttMinUsed;
  
  // 缓存本次 process 的 RTT_min 和 CWND_BEminRTT
  m_predOutRttMin       = rttMinUsed;
  m_predOutCwndBeMinRtt = cwndBeMinRttB;
  
  
  const auto t1 = Clock::now ();
  const double timePredMs =
    std::chrono::duration<double, std::milli> (t1 - t0).count ();

  ++m_predProcessIndex;
  m_predAckCount      = 0;
  m_predCollectActive = true;
  
  m_emergencyInThisProcess = false;
  m_dropInThisProcess      = false;

  m_predRowPending    = true;
  m_predOutTimeMs     = nextRowStartMs;
  m_predOutRtt        = rttPredMs;
  m_predOutPRtt       = pRtt;
  m_predOutBwRef      = bwRefBpms;
  m_predOutCwndPredB  = cwndPredRbB;
  m_predOutBwEvar     = bwEBpms;
  m_predOutPBand      = pB;
  m_predOutCwndEB     = cwndEB;
  m_predOutTimePredMs = timePredMs;

  const double t_ms = std::max (0.0, timePredMs);
  const uint64_t dt_ns =
    static_cast<uint64_t> (std::llround (t_ms * 1e6)); // 1ms = 1e6ns
  m_predCollectEv = Simulator::Schedule (
    NanoSeconds (dt_ns),
    &TcpAgentApp::OnPredCollectEnd,
    this);
}

void
TcpAgentApp::WritePcHeaderIfNeeded ()
{
  if (m_pcHeaderWritten || !m_pcCsv.is_open ()) return;
  m_pcCsv << "process,time_ack(ms),RTT_ack(ms)\n";
  m_pcHeaderWritten = true;
}

void
TcpAgentApp::OnPredCollectEnd ()
{
  if (!m_predCollectActive)
    {
      return;
    }
  m_predCollectActive = false;

  if (m_predRowPending && m_predCsv.is_open ())
    {
      m_predCsv << m_predOutTimeMs << ","
                << std::fixed << std::setprecision (3) << m_predOutRtt << ","
                << m_predOutPRtt << ","
                << std::fixed << std::setprecision (3) << m_predOutRttMin << ","
                << std::fixed << std::setprecision (6) << m_predOutBwRef << ","
                << static_cast<long long> (std::llround (m_predOutCwndPredB)) << ","
                << std::fixed << std::setprecision (6) << m_predOutBwEvar << ","
                << m_predOutPBand << ","
                << static_cast<long long> (std::llround (m_predOutCwndEB)) << ","
                << static_cast<long long> (std::llround (m_predOutCwndBeMinRtt)) << ","
                << std::fixed << std::setprecision (3) << m_predOutTimePredMs << ","
                << m_predAckCount
                << "\n";

      if (m_corrector)
        {
          m_corrector->OnProcessEnd (
            m_predProcessIndex,
            m_predOutTimePredMs,
            m_predOutRtt,
            m_rowTcpBpms,
            m_predOutBwEvar,
            m_predOutCwndPredB,
            m_predOutCwndEB,
            m_predOutCwndBeMinRtt,
            m_predAckCount,
            m_dropInThisProcess);
        }

      // ===== 紧急事件触发 =====
       if (m_enableEmergencyWriteback && m_emergencyInThisProcess && m_enableCwndControl && m_tcp && m_corrector)
         {
          // pred_rb：不立刻写回 fin_rb；而是“延迟 1 个 tick”，在第二个 tick 内开始写回最新 pred_rb
          if (m_cwndTargetMode == "pred_rb")
             {
              // 丢弃本次 process 产生的 cwndTarget，确保后续应用的是“最新的 pred_rb”
              double dummy = 0.0;
              (void) m_corrector->PopCwndTarget (dummy);

              // 清掉可能存在的 pending/deferred，避免后续写回旧值
               m_evarSessionPending = false;
               m_evarMonitoring     = false;
               m_deferredCwndB      = 0.0;

              // phase=1：下一次 tick 跳过写回（像 none）；
              // phase=2：再下一次 tick 强制进入 EVAR active 并开始 pred_rb 写回
              m_predRbEmergencyPhase = 1;
            }
          else
            {
              // 其它模式保持原样：立刻写回 fin_rb，并强制进入 EVAR active
              double finRbB = 0.0;
              if (m_corrector->PeekLastFinRb (finRbB) && std::isfinite (finRbB) && finRbB > 0.0)
                {
                  if (m_cwndLimitWindow > 0 && m_cwndLimitB > 0.0 && finRbB > m_cwndLimitB)
                    {
                      finRbB = m_cwndLimitB;
                    }
                  uint64_t val = static_cast<uint64_t> (finRbB);
                  if (val == 0) val = 1;
                  if (val > std::numeric_limits<uint32_t>::max ())
                    {
                      val = std::numeric_limits<uint32_t>::max ();
                    }
                  const uint32_t cwndBytes = static_cast<uint32_t> (val);
                  NS_ABORT_MSG_IF(!m_enableCwndControl || !m_enablePred, "External CWND write in pure TCP mode");
      m_tcp->SetCwndBytes (cwndBytes);
                  m_forceEvarActive    = true;
                  m_evarSessionActive  = true;
                  m_evarSessionPending = false;
                  m_evarMonitoring     = false;
                  m_deferredCwndB      = 0.0;
                  double dummy = 0.0;
                  (void) m_corrector->PopCwndTarget (dummy);
                }
             }
         } 

    } // close: if (m_predRowPending && m_predCsv.is_open ())

  m_predRowPending = false;
  m_predAckCount   = 0;
}

void
TcpAgentApp::OnTick ()
{
  const uint64_t t_now_ms = Simulator::Now ().GetMilliSeconds ();

  bool skipApplyThisTick = false;

  // pred_rb：紧急事件不立刻写回；下一次 tick 跳过写回，第二次 tick 才开始 pred_rb 写回
  if (m_cwndTargetMode == "pred_rb")
    {
      if (m_predRbEmergencyPhase == 1)
        {
          skipApplyThisTick = true;
          m_predRbEmergencyPhase = 2;
        }
      else if (m_predRbEmergencyPhase == 2)
        {
          m_forceEvarActive    = true;
          m_evarSessionActive  = true;
          m_evarSessionPending = false;
          m_evarMonitoring     = false;
          m_deferredCwndB      = 0.0;
          m_predRbEmergencyPhase = 0;
        }
    }

  // ---- 紧急事件触发：强制进入 EVAR active，并优先使用 ApplyPredictedCwndIfReady() ----
  if (m_forceEvarActive)
    {
      if (m_enableCwndControl && !skipApplyThisTick)
        {
          ApplyPredictedCwndIfReady ();
        }
      FinalizeBucketAt (t_now_ms);
      PredictAndWriteIfReady (t_now_ms);
    }
  // ---- 基于观测 CWND 检测 NewReno 掉窗，并决定是否进入“监测阶段” ----
  else if (m_ccType == 1)
    {
      // CCtype=1：保持现有顺序：先判断/写回 CWND，再观测，再预测，再修正
      if (m_enableCwndControl && !skipApplyThisTick)
        {
          ApplyPredictedCwndIfReady ();
        }

      FinalizeBucketAt (t_now_ms);
      PredictAndWriteIfReady (t_now_ms);
    }
  else // m_ccType == 2
    {
      // CCtype=2：先观测，再决定是否写回 CWND，再预测，再修正
      FinalizeBucketAt (t_now_ms);

      if (m_enableCwndControl && !skipApplyThisTick)
        {
          ApplyPredictedCwndIfPredGeObs ();
        }

      PredictAndWriteIfReady (t_now_ms);
    }

  m_data.Sample(m_sink ? m_sink->GetTotalRx() : 0);
  ++m_rowIndex;
  m_tickEv = Simulator::Schedule (m_tickInterval,
                                  &TcpAgentApp::OnTick, this);
}

} // namespace ns3

