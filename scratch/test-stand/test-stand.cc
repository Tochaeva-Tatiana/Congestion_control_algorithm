#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/ipv4-global-routing-helper.h"
#include "ns3/data-rate.h"
#include "ns3/nstime.h"
#include "ns3/pointer.h"
#include "ns3/traffic-control-module.h"

#include "tcp-agent-app.h"
#include "tcp-sink-app.h"
#include "channel-module.h"
#include "noise-app.h"
#include "pred-correct-app.h"
#include "tcp-probes.h"
#include <fstream>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <filesystem>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE ("TestStandMain");

static Time
ParseTimeOrDie (const std::string& s)
{
  TimeValue tv;
  bool ok = tv.DeserializeFromString (s, MakeTimeChecker ());
  NS_ABORT_MSG_IF (!ok, "Bad time string: " << s);
  return tv.Get ();
}

int
main (int argc, char *argv[])
{
  double      simDurationSec = 30.0;
  std::string p2pRate        = "10Mbps";
  std::string p2pDelay       = "10ms";
  uint16_t    serverPort     = 5000;
  uint32_t    pktSize        = 1000;

  double      tickIntervalMs = 20.0;
  double      limit          = 1.0;
  double      rttUpperFactor = 5.5; //RTT上界
  double      rttLowerFactor = 2.0; //RTT下界
  uint32_t    cwndLimit      = 5000; //cwnd最大值窗口
  
  
  std::string qosCsvName     = "experiment_data.csv";

  bool        enablePred     = true;
  uint32_t    predWindow     = 5000;
  uint32_t    predVarOrder   = 4;
  double      predExpAlpha   = 0.8;
  double      predQuantile   = 0.80;
  uint32_t    predWarmDrop   = 100;
  uint32_t    predHorizon    = 180;  // 调整每次预测的计算时间
  uint32_t    windowMinRtt   = 5000; // 最小RTT统计窗口，0-不启用

  std::string predCsvName    = "QoS-P.csv";
  std::string pcCsvName      = "QoS-PC.csv";

  std::string pcCorrCsvName  = "QoS-P-Corr.csv";

  std::string pcAlphaMode    = "A";
  double      pcRho          = 0.9;
  uint32_t    pcThetaK       = 10;
  bool        pcUseMonotone  = true;
  uint32_t    pcAlphaSegMode = 1; // 0=关闭复合α; 1=方式1; 2=方式2
  
  std::string cwndTargetMode = "none";//选择哪个变量作为下一个区间的CWND 目标模式（none/pred_rb/e/fin_e/fin_rb/be_min/fin_be_min）
  
  uint32_t CCtype = 1; // cwnd使用方式，1是指只有cwnd出现下降才触发，2是指只有预测cwnd大于观测cwnd时才触发

  bool        enableEmergencyWriteback = true;
  
  std::string noiseScenario  = "None";
  uint32_t    udpPacketSize  = 1000;
  uint16_t    udpPortBase    = 7000;

  double      A_RateMbps     = 30.0;

  double      B_RateMbps     = 180.0;
  double      B_StartAtSec   = 200.0;

  double      C_Rate1Mbps    = 100.0;
  double      C_Rate2Mbps    = 180.0;
  double      C_PeriodSec    = 3.0;


  // Scenario D (Poisson)
  double      D_RatePerc     = 30.0;
  double      D_IntervalSec  = 0.001;
  uint32_t    D_RandomSeed   = 1;

  auto wallNow = std::chrono::system_clock::now();
  std::time_t wallTime = std::chrono::system_clock::to_time_t(wallNow);
  std::ostringstream stamp;
  stamp << std::put_time(std::localtime(&wallTime), "%Y-%m-%d_%H-%M-%S");
  const auto micros = std::chrono::duration_cast<std::chrono::microseconds>(wallNow.time_since_epoch()).count() % 1000000;
  stamp << '_' << std::setw(6) << std::setfill('0') << micros;
  std::string runId = stamp.str();
  std::string outputDirectory = "data";
  std::string tcpAlgo="WestwoodPlusCustom";
  std::string probe="none";
  uint32_t seed=1,run=1,delAck=2,connections=1;
  bool sack=true;
  uint64_t finiteBytes=0;
  CommandLine cmd;
  cmd.AddValue("outputDir","Root directory for experiment CSV files",outputDirectory);
  cmd.AddValue("runId","Timestamp used for saved data and plot filename",runId);
  cmd.AddValue("finiteBytes","0=unlimited; otherwise send finite bytes including partial tail",finiteBytes);
  cmd.AddValue("connections","One or two independent target TCP sockets",connections);
  cmd.AddValue("tcpAlgo","WestwoodPlusCustom|WestwoodPlus|NewReno|Cubic",tcpAlgo);
  cmd.AddValue("probe","none|fast-loss|rto|ack-compression",probe);
  cmd.AddValue("seed","ns-3 RNG seed",seed);cmd.AddValue("run","ns-3 RNG run",run);
  cmd.AddValue("delAck","Delayed ACK segment count",delAck);cmd.AddValue("sack","Enable SACK",sack);
  cmd.AddValue ("dur",   "Simulation duration (seconds)",   simDurationSec);
  cmd.AddValue ("rate",  "P2P data rate (e.g. 200Mbps)",    p2pRate);
  cmd.AddValue ("delay", "One-way delay (e.g. 10ms)",       p2pDelay);
  cmd.AddValue ("pkt",   "TCP packet size (bytes)",         pktSize);
  cmd.AddValue ("qos",   "Numeric measurements CSV file name",               qosCsvName);
  cmd.AddValue ("tick",  "Data sampling interval (ms)",      tickIntervalMs);
  cmd.AddValue ("limit",  "Base RTT limit(ms) for pediction range check", limit);
  cmd.AddValue ("rttHiFactor", "Upper RTT factor (hi*limit) for prediction check", rttUpperFactor);
  cmd.AddValue ("rttLoFactor", "Lower RTT factor (lo*limit) for prediction check", rttLowerFactor);
  cmd.AddValue ("CWNDlimit", "CWND history window length (rows) for CWND limit", cwndLimit);

  cmd.AddValue ("enablePred", "Enable prediction (QoS-P / QoS-PC)", enablePred);
  cmd.AddValue ("W",          "Prediction window W",                predWindow);
  cmd.AddValue ("p",          "VAR order p",                        predVarOrder);
  cmd.AddValue ("alpha",      "Exponential weight alpha",           predExpAlpha);
  cmd.AddValue ("q",          "Bandwidth quantile (0.1)",           predQuantile);
  cmd.AddValue ("drop",       "Warmup drop rows",                   predWarmDrop);
  cmd.AddValue ("H",          "Train horizon H (0=all)",            predHorizon);
  cmd.AddValue ("pred",       "QoS-P CSV file name",                predCsvName);
  cmd.AddValue ("pc",         "QoS-PC CSV file name",               pcCsvName);

  cmd.AddValue ("pcCorr",     "QoS-P-Corr CSV file name",           pcCorrCsvName);
  cmd.AddValue ("PcAlphaMode","Correction alpha mode: A|B",         pcAlphaMode);
  cmd.AddValue ("PcRho",      "Exponential weight rho",             pcRho);
  cmd.AddValue ("PcThetaK",   "Theta rolling window K",             pcThetaK);
  cmd.AddValue ("PcUseMono",  "Use monotonicity condition in pred-correct (0/1)", pcUseMonotone);
  
  cmd.AddValue ("PcAlphaSegMode",
                "Composite alpha segmentation mode: "
                "0=off, 1=3-chunk, 2=multi-segment",
                pcAlphaSegMode);
  
  cmd.AddValue ("CwndTargetMode",
                "CWND control source in QoS-P-Corr: "
                "none|pred_rb|e|fin_e|fin_rb",
                cwndTargetMode);
  
  cmd.AddValue ("CCtype",
              "Congestion control types: 1=legacy, 2=pred>=obs apply",
              CCtype);
  
  cmd.AddValue ("EnableEmergencyWriteback",
                "Emergency writeback: if CongState/ssthresh changes during prediction window, write fin_rb immediately",
                enableEmergencyWriteback);  
  
  cmd.AddValue ("WindowminRTT",
              "RTT history window length (rows) for RTT_min",
              windowMinRtt);

  cmd.AddValue ("noise",   "Noise scenario: A|B|C|D|None",            noiseScenario);
  cmd.AddValue ("udpSz",   "Noise UDP packet size",                 udpPacketSize);
  cmd.AddValue ("udpBase", "Noise UDP port base",                   udpPortBase);
  cmd.AddValue ("A",       "A: rate (Mbps)",                        A_RateMbps);
  cmd.AddValue ("B",       "B: rate (Mbps)",                        B_RateMbps);
  cmd.AddValue ("Bstart",  "B: start at (s)",                       B_StartAtSec);
  cmd.AddValue ("C1",      "C: flow1 rate (Mbps)",                  C_Rate1Mbps);
  cmd.AddValue ("C2",      "C: flow2 rate (Mbps)",                  C_Rate2Mbps);
  cmd.AddValue ("Cper",    "C: on/off period (s)",                  C_PeriodSec);
  
  cmd.AddValue ("Dnp",     "D: mean load percentage (np%) for Poisson noise", D_RatePerc);
  cmd.AddValue ("Dint",    "D: update interval (sec) for Poisson noise",      D_IntervalSec);
  cmd.AddValue ("Dseed",   "D: random seed for Poisson noise",                D_RandomSeed);  

  cmd.Parse (argc, argv);
  NS_ABORT_MSG_IF(connections<1 || connections>2,"connections must be 1 or 2");
  NS_ABORT_MSG_IF(tcpAlgo!="WestwoodPlusCustom" && tcpAlgo!="WestwoodPlus" && tcpAlgo!="NewReno" && tcpAlgo!="Cubic","Unknown tcpAlgo: "<<tcpAlgo);
  NS_ABORT_MSG_IF(noiseScenario!="None" && noiseScenario!="A" && noiseScenario!="B" && noiseScenario!="C" && noiseScenario!="D","Unknown V11 noise: "<<noiseScenario);
  NS_ABORT_MSG_IF(probe!="none" && probe!="fast-loss" && probe!="partial-loss" && probe!="rto" && probe!="ack-compression","Unknown probe: "<<probe);
  // The executable itself creates its output directory. No launcher is needed.
  const auto projectDirectory = std::filesystem::current_path();
  const auto dataDirectory = std::filesystem::absolute(std::filesystem::path(outputDirectory) / tcpAlgo / runId);
  std::filesystem::create_directories(dataDirectory);
  std::filesystem::current_path(dataDirectory);
  // This entry point is explicitly a pure TCP experiment, regardless of legacy EVAR options.
  enablePred=false;cwndTargetMode="none";enableEmergencyWriteback=false;
  TypeId target=TypeId::LookupByName("ns3::Tcp"+tcpAlgo);
  RngSeedManager::SetSeed(seed);RngSeedManager::SetRun(run);
  Config::SetDefault("ns3::TcpSocket::SegmentSize",UintegerValue(pktSize));
  Config::SetDefault("ns3::TcpSocket::DelAckCount",UintegerValue(delAck));
  Config::SetDefault("ns3::TcpSocketBase::Sack",BooleanValue(sack));
  Config::SetDefault("ns3::TcpL4Protocol::RecoveryType",TypeIdValue(TcpPrrRecovery::GetTypeId()));
  Config::SetDefault("ns3::DropTailQueue<Packet>::MaxSize",QueueSizeValue(QueueSize("100p")));
  Config::SetDefault("ns3::FifoQueueDisc::MaxSize",QueueSizeValue(QueueSize("1000p")));

  Config::SetDefault ("ns3::TcpL4Protocol::SocketType",
                      StringValue ("ns3::TcpNewReno"));
                      //StringValue ("ns3::TcpCubic"));
                      //StringValue ("ns3::TcpBbr"));
                      
  Config::SetDefault ("ns3::TcpSocket::SndBufSize",
                      UintegerValue (4 * 1024 * 1024));
  Config::SetDefault ("ns3::TcpSocket::RcvBufSize",
                      UintegerValue (4 * 1024 * 1024));

  NodeContainer nodes;
  nodes.Create (2);
  Ptr<Node> client = nodes.Get (0);
  Ptr<Node> server = nodes.Get (1);

  InternetStackHelper internet;
  internet.Install (nodes);

  Ptr<ChannelModule> ch = CreateObject<ChannelModule> ();
  ch->Configure (DataRate (p2pRate), ParseTimeOrDie (p2pDelay));

  NetDeviceContainer ndc;
  Ipv4InterfaceContainer ifs;
  ch->Install (client, server, ndc, ifs);

  // ===== QueueDisc：只在设备尚未安装 Root QueueDisc 时才安装 =====
  bool needInstallQdisc = true;

  Ptr<TrafficControlLayer> tclClient = client->GetObject<TrafficControlLayer> ();
  Ptr<TrafficControlLayer> tclServer = server->GetObject<TrafficControlLayer> ();

  if (tclClient && tclServer)
    {
      Ptr<QueueDisc> q0 = tclClient->GetRootQueueDiscOnDevice (ndc.Get (0));
      Ptr<QueueDisc> q1 = tclServer->GetRootQueueDiscOnDevice (ndc.Get (1));

      // 任一端已有 root qdisc，说明系统已经装过了：不要重复安装（否则会触发 NS_FATAL）
      if (q0 || q1)
        {
          needInstallQdisc = false;
        }
    }

  if (needInstallQdisc)
    {
      TrafficControlHelper tch;
      tch.SetRootQueueDisc ("ns3::PfifoFastQueueDisc");
      tch.Install (ndc);
    }

  InstallTcpProbe(probe,nodes,ndc,ifs,simDurationSec);
  // QueueDisc 无论是否由我们安装，都在这里补挂 Drop trace
  ch->AttachQueueDiscDropTraces (client, server, ndc);

  // QueueDisc 安装后，补挂 Drop trace（顺序必须在 Install 之后）
  // Duplicate Drop subscription removed (measurement fix).
  

  // One metadata CSV, independent from numeric measurements.
  std::ofstream metadata("experiment_metadata.csv");
  metadata << std::setprecision(17) << "parameter,value\n"
    << "algorithm," << tcpAlgo << '\n'
    << "tcp_typeid," << target.GetName() << '\n'
    << "started_at," << runId << '\n'
    << "ns3_version,3.43\nstand,V11\n"
    << "data_directory," << dataDirectory.string() << '\n'
    << "data_file," << qosCsvName << '\n'
    << "duration_s," << simDurationSec << '\n'
    << "tcp_start_s,0.5\n"
    << "simulation_stop_s," << simDurationSec + 0.5 << '\n'
    << "sampling_interval_ms," << tickIntervalMs << '\n'
    << "link_rate," << p2pRate << '\n'
    << "one_way_delay," << p2pDelay << '\n'
    << "mss_bytes," << pktSize << '\n'
    << "recovery,TcpPrrRecovery\n"
    << "sack," << sack << '\n'
    << "delayed_ack_segments," << delAck << '\n'
    << "send_buffer_bytes,4194304\nreceive_buffer_bytes,4194304\n"
    << "connections," << connections << '\n'
    << "finite_bytes," << finiteBytes << '\n'
    << "seed," << seed << '\n' << "run," << run << '\n'
    << "noise," << noiseScenario << '\n'
    << "noise_packet_bytes," << udpPacketSize << '\n'
    << "noise_A_mbps," << A_RateMbps << '\n'
    << "noise_B_mbps," << B_RateMbps << '\n'
    << "noise_B_start_s," << B_StartAtSec << '\n'
    << "noise_C1_mbps," << C_Rate1Mbps << '\n'
    << "noise_C2_mbps," << C_Rate2Mbps << '\n'
    << "noise_C_period_s," << C_PeriodSec << '\n'
    << "noise_D_percent," << D_RatePerc << '\n'
    << "noise_D_interval_s," << D_IntervalSec << '\n'
    << "noise_D_seed," << D_RandomSeed << '\n'
    << "probe," << probe << '\n'
    << "prediction_enabled,0\nexternal_cwnd_control,0\n"
    << "bandwidth_estimator," << ((tcpAlgo == "WestwoodPlusCustom" || tcpAlgo == "WestwoodPlus") ? "Tustin" : "none") << '\n';
  for (uint32_t d = 0; d < 2; ++d) {
    auto queue = nodes.Get(d)->GetObject<TrafficControlLayer>()->GetRootQueueDiscOnDevice(ndc.Get(d));
    metadata << "qdisc_" << d << "_type," << (queue ? queue->GetInstanceTypeId().GetName() : "none") << '\n';
    if (queue) metadata << "qdisc_" << d << "_size," << queue->GetMaxSize() << '\n';
  }
  metadata.close();
  Ipv4Address serverAddr = ifs.GetAddress (1);

  Ipv4GlobalRoutingHelper::PopulateRoutingTables ();

  TcpSinkApp sink;
  sink.Install (server,
                InetSocketAddress (Ipv4Address::GetAny (), serverPort),
                serverPort);

  Ptr<PredCorrectApp> corr;
  if (enablePred)
    {
      corr = CreateObject<PredCorrectApp> ();
      corr->SetOutputFile  (pcCorrCsvName);
      corr->SetAlphaMode   ( (pcAlphaMode == "B") ? 'B' : 'A' );
      corr->SetThetaUseRatio (true);
      corr->SetThetaWindow (pcThetaK);
      corr->SetRho         (pcRho);
      corr->SetUseMonotone (pcUseMonotone);
      
      corr->SetAlphaSegMode (pcAlphaSegMode);
      
      corr->SetCwndTargetMode (cwndTargetMode);

      corr->SetPcCsvName ("QoS-PC-CorrHelper.csv");
    }

  Ptr<TcpAgentApp> app = CreateObject<TcpAgentApp> ();
  app->SetTcpAlgorithm(target);
  app->SetFiniteBytes(finiteBytes);

  app->SetAttribute ("PeerAddress",
                     AddressValue (serverAddr));
  app->SetAttribute ("PeerPort",   UintegerValue (serverPort));

  app->SetAttribute ("Channel",      PointerValue (ch));
  app->SetAttribute ("PacketSize",   UintegerValue (pktSize));
  app->SetAttribute ("TickInterval", TimeValue (MilliSeconds (tickIntervalMs)));
  app->SetAttribute ("RttLimit",     DoubleValue(limit));
  app->SetAttribute ("RttUpperFactor",  DoubleValue (rttUpperFactor));
  app->SetAttribute ("RttLowerFactor",  DoubleValue (rttLowerFactor));
  app->SetAttribute ("CwndLimitWindow", UintegerValue (cwndLimit));

  app->SetAttribute ("EnableQosCsv", BooleanValue (false));
  app->SetAttribute ("QosCsvName",   StringValue (qosCsvName));
  
  app->SetAttribute ("RttMinWindow", UintegerValue (windowMinRtt));

  
   // 只有在启用预测、且 CwndTargetMode 不是 "none" 时，才允许写回 CWND
  bool enableCwndControl = enablePred && (cwndTargetMode != "none");
  app->SetAttribute ("EnableCwndControl", BooleanValue (enableCwndControl));
  app->SetAttribute ("EnableEmergencyWriteback", BooleanValue (enableEmergencyWriteback));
  app->SetAttribute ("CwndTargetMode", StringValue (cwndTargetMode));
  
  app->SetAttribute ("CCtype", UintegerValue (CCtype));

  app->SetAttribute ("EnablePred", BooleanValue (enablePred));
  app->SetAttribute ("PredWindow",       UintegerValue (predWindow));
  app->SetAttribute ("PredAROrder",      UintegerValue (predVarOrder));
  app->SetAttribute ("PredExpAlpha",     DoubleValue  (predExpAlpha));
  app->SetAttribute ("PredQuantile",     DoubleValue  (predQuantile));
  app->SetAttribute ("PredWarmupDrop",   UintegerValue (predWarmDrop));
  app->SetAttribute ("PredTrainHorizon", UintegerValue (predHorizon));
  app->SetAttribute ("PredCsvName",      StringValue   (predCsvName));
  app->SetAttribute ("PcCsvName",        StringValue   (pcCsvName));

  app->SetSink (sink.GetSink ());

  if (corr)
    {
      app->SetCorrector (corr);
    }

  client->AddApplication (app);
  app->SetStartTime (Seconds (0.50));
  app->SetStopTime  (Seconds (simDurationSec));

  TcpSinkApp sink2;
  if(connections==2){
    sink2.Install(server,InetSocketAddress(Ipv4Address::GetAny(),5001),5001);
    auto a=CreateObject<TcpAgentApp>();a->SetTcpAlgorithm(target);
    a->SetAttribute("PeerAddress",AddressValue(serverAddr));a->SetAttribute("PeerPort",UintegerValue(5001));
    // Only primary agent owns the shared channel measurement bucket.
    a->SetAttribute("PacketSize",UintegerValue(pktSize));
    a->SetAttribute("EnablePred",BooleanValue(false));a->SetAttribute("CwndTargetMode",StringValue("none"));
    a->SetAttribute("EnableCwndControl",BooleanValue(false));a->SetAttribute("EnableEmergencyWriteback",BooleanValue(false));
    a->SetAttribute("EnableQosCsv",BooleanValue(false));
    a->SetAttribute("QosCsvName",StringValue("experiment_data_second.csv"));a->SetAttribute("TickInterval",TimeValue(MilliSeconds(tickIntervalMs)));
    a->SetSink(sink2.GetSink());client->AddApplication(a);a->SetStartTime(Seconds(.7));a->SetStopTime(Seconds(simDurationSec-.2));
  }

  if (noiseScenario == "A" || noiseScenario == "B" || noiseScenario == "C" || noiseScenario == "D")
    {
      Ptr<NoiseApp> noise = CreateObject<NoiseApp> ();
      noise->SetPeers (client, server, serverAddr);
      noise->SetAttribute ("Scenario",      StringValue (noiseScenario));
      noise->SetAttribute ("UdpPacketSize", UintegerValue (udpPacketSize));
      noise->SetAttribute ("UdpPortBase",   UintegerValue (udpPortBase));
      noise->SetAttribute ("A_RateMbps",    DoubleValue (A_RateMbps));
      noise->SetAttribute ("B_RateMbps",    DoubleValue (B_RateMbps));
      noise->SetAttribute ("B_StartAtSec",  DoubleValue (B_StartAtSec));
      noise->SetAttribute ("C_Rate1Mbps",   DoubleValue (C_Rate1Mbps));
      noise->SetAttribute ("C_Rate2Mbps",   DoubleValue (C_Rate2Mbps));
      noise->SetAttribute ("C_PeriodSec",   DoubleValue (C_PeriodSec));

      // Scenario D: Poisson parameters and link rate context
      noise->SetAttribute ("D_RatePerc",    DoubleValue  (D_RatePerc));
      noise->SetAttribute ("D_IntervalSec", DoubleValue  (D_IntervalSec));
      noise->SetAttribute ("D_RandomSeed",  UintegerValue (D_RandomSeed));
      noise->SetAttribute ("LinkRate",      StringValue   (p2pRate));
      noise->SetAttribute ("SimDuration",   DoubleValue   (simDurationSec));
      noise->SetAttribute ("NoiseCsvName",  StringValue   ("noise.csv"));
      noise->SetAttribute ("NoiseLogIntervalMs", DoubleValue (tickIntervalMs));
      

      client->AddApplication (noise);
      noise->SetStartTime (Seconds (0.40));
      noise->SetStopTime  (Seconds (simDurationSec));
    }

  Simulator::Stop (Seconds (simDurationSec + 0.5));
  Simulator::Run ();
  Simulator::Destroy ();
  std::cout << "Data: " << (dataDirectory / qosCsvName).string() << '\n'
            << "Parameters: " << (dataDirectory / "experiment_metadata.csv").string() << '\n'
            << "Plot command:\npython3 \"" << (projectDirectory / "plot_experiments.py").string()
            << "\" \"" << dataDirectory.string() << "\"\n";
  return 0;
}

