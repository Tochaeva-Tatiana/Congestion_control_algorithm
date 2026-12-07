#include "noise-app.h"
#include "ns3/string.h"
#include "ns3/double.h"
#include "ns3/boolean.h"
#include "ns3/uinteger.h"

#include "ns3/data-rate.h"
#include "poisson-generator.h"

#include <cctype>
#include <iomanip>
#include <stdexcept>

namespace {
// Parse "200Mbps" / "1Gbps" / "800kbps" into Mbps.
double
ParseRateString (const std::string& rateStr)
{
  std::string numberStr;
  for (char c : rateStr)
    {
      if (std::isdigit (static_cast<unsigned char> (c)) || c == '.')
        {
          numberStr += c;
        }
      else if (!numberStr.empty ())
        {
          break;
        }
    }

  if (numberStr.empty ())
    {
      throw std::invalid_argument ("Cannot parse rate string: " + rateStr);
    }

  double value = std::stod (numberStr);

  if (rateStr.find ("Gbps") != std::string::npos ||
      rateStr.find ("Gb/s") != std::string::npos)
    {
      value *= 1000.0;
    }
  else if (rateStr.find ("kbps") != std::string::npos ||
           rateStr.find ("kb/s") != std::string::npos)
    {
      value /= 1000.0;
    }
  // Default: Mbps
  return value;
}
} // namespace

namespace ns3 {
// V11 scenario D needs a source that can actually pause at a zero rate.
// OnOffApplication's running DataRate attribute neither cancels the old timer
// nor handles zero in ScheduleNextTx (division by zero). Isolate the fix here.
class PoissonUdpSource : public Application {
public:
 static TypeId GetTypeId(){static TypeId tid=TypeId("ns3::PoissonUdpSource").SetParent<Application>().AddConstructor<PoissonUdpSource>();return tid;}
 Address peer;uint32_t size{1000};DataRate rate{0};Ptr<Socket> socket;EventId event;bool running{false};
 double remainingBits{8000};Time lastUpdate{Seconds(0)};
 std::ofstream txlog;
 void ChangeRate(DataRate next){
  if(running){remainingBits=std::max(0.0,remainingBits-(Simulator::Now()-lastUpdate).GetSeconds()*rate.GetBitRate());}
  event.Cancel();rate=next;lastUpdate=Simulator::Now();if(running)Schedule();
 }
 void Schedule(){if(running && rate.GetBitRate()>0)event=Simulator::Schedule(Seconds(remainingBits/rate.GetBitRate()),&PoissonUdpSource::Send,this);}
 void Send(){if(!running)return;socket->Send(Create<Packet>(size));txlog<<std::setprecision(17)<<Simulator::Now().GetSeconds()<<','<<size<<','<<rate.GetBitRate()<<'\n';remainingBits=8.0*size;lastUpdate=Simulator::Now();Schedule();}
 void StartApplication()override{socket=Socket::CreateSocket(GetNode(),UdpSocketFactory::GetTypeId());socket->Bind();socket->Connect(peer);txlog.open("poisson-source.csv");txlog<<"time_s,payload_bytes,configured_bps\n";running=true;remainingBits=8.0*size;lastUpdate=Simulator::Now();Schedule();}
 void StopApplication()override{running=false;event.Cancel();if(socket)socket->Close();}
 void DoDispose()override{StopApplication();socket=nullptr;Application::DoDispose();}
};


NS_OBJECT_ENSURE_REGISTERED (NoiseApp);

TypeId
NoiseApp::GetTypeId (void)
{
  static TypeId tid = TypeId ("ns3::NoiseApp")
    .SetParent<Application> ()
    .SetGroupName ("Applications")
    .AddConstructor<NoiseApp> ()

    .AddAttribute ("Scenario",      "Noise scenario: A | B | C | D | None",
                   StringValue ("None"),
                   MakeStringAccessor (&NoiseApp::m_scenario),
                   MakeStringChecker ())
    .AddAttribute ("UdpPacketSize", "UDP packet size (bytes)",
                   UintegerValue (1000),
                   MakeUintegerAccessor (&NoiseApp::m_udpPacketSize),
                   MakeUintegerChecker<uint32_t> (1))
    .AddAttribute ("UdpPortBase",   "Base UDP dst port for noise",
                   UintegerValue (7000),
                   MakeUintegerAccessor (&NoiseApp::m_udpPortBase),
                   MakeUintegerChecker<uint16_t> (1024))

    .AddAttribute ("A_RateMbps", "Constant UDP rate for scenario A",
                   DoubleValue (160.0),
                   MakeDoubleAccessor (&NoiseApp::m_A_rateMbps),
                   MakeDoubleChecker<double> (0.0))

    .AddAttribute ("B_RateMbps", "UDP rate for scenario B",
                   DoubleValue (180.0),
                   MakeDoubleAccessor (&NoiseApp::m_B_rateMbps),
                   MakeDoubleChecker<double> (0.0))
    .AddAttribute ("B_StartAtSec", "Start time (s) for scenario B",
                   DoubleValue (200.0),
                   MakeDoubleAccessor (&NoiseApp::m_B_startSec),
                   MakeDoubleChecker<double> (0.0))

    .AddAttribute ("C_Rate1Mbps", "Rate of flow-1 in scenario C",
                   DoubleValue (100.0),
                   MakeDoubleAccessor (&NoiseApp::m_C_rate1Mbps),
                   MakeDoubleChecker<double> (0.0))
    .AddAttribute ("C_Rate2Mbps", "Rate of flow-2 in scenario C",
                   DoubleValue (180.0),
                   MakeDoubleAccessor (&NoiseApp::m_C_rate2Mbps),
                   MakeDoubleChecker<double> (0.0))
    .AddAttribute ("C_PeriodSec", "On/Off period (s) for both flows in scenario C",
                   DoubleValue (3.0),
                   MakeDoubleAccessor (&NoiseApp::m_C_periodSec),
                   MakeDoubleChecker<double> (0.001))
    
    // Scenario D: dynamic Poisson background noise
    .AddAttribute ("D_RatePerc", "D: mean load percentage (np%) for Poisson noise",
                   DoubleValue (30.0),
                   MakeDoubleAccessor (&NoiseApp::m_D_ratePerc),
                   MakeDoubleChecker<double> (0.0))
    .AddAttribute ("D_IntervalSec", "D: update interval (sec) for Poisson noise",
                   DoubleValue (0.001),
                   MakeDoubleAccessor (&NoiseApp::m_D_intervalSec),
                   MakeDoubleChecker<double> (1e-9))
    .AddAttribute ("LinkRate", "P2P link data rate (e.g., 200Mbps)",
                   StringValue ("200Mbps"),
                   MakeStringAccessor (&NoiseApp::m_linkRate),
                   MakeStringChecker ())
    .AddAttribute ("D_RandomSeed", "D: random seed for Poisson distribution",
                   UintegerValue (1),
                   MakeUintegerAccessor (&NoiseApp::m_D_randomSeed),
                   MakeUintegerChecker<uint32_t> ())
    .AddAttribute ("SimDuration", "Simulation duration in seconds",
                   DoubleValue (300.0),
                   MakeDoubleAccessor (&NoiseApp::m_simDurationSec),
                   MakeDoubleChecker<double> (0.1))
    .AddAttribute ("NoiseCsvName", "Noise CSV filename (Scenario D)",
                   StringValue ("noise.csv"),
                   MakeStringAccessor (&NoiseApp::m_noiseCsvName),
                   MakeStringChecker ())
    .AddAttribute ("NoiseLogIntervalMs", "Noise logging interval (ms), align with TCPAgent tick",
                   DoubleValue (1.0),
                   MakeDoubleAccessor (&NoiseApp::m_noiseLogIntervalMs),
                   MakeDoubleChecker<double> (0.0))
    ;

  return tid;
}

NoiseApp::NoiseApp ()
  : m_udpPacketSize (1000),
    m_udpPortBase   (7000),
    m_A_rateMbps    (160.0),
    m_B_rateMbps    (180.0),
    m_B_startSec    (200.0),
    m_C_rate1Mbps   (100.0),
    m_C_rate2Mbps   (180.0),
    m_C_periodSec   (3.0),
    m_D_ratePerc    (30.0),
    m_D_intervalSec (0.001),
    m_linkRate      ("200Mbps"),
    m_D_randomSeed  (1),
    m_simDurationSec(300.0), 
    m_noiseCsvName ("noise.csv"),
    m_noiseLogIntervalMs (1.0),
    m_noiseHeaderWritten (false),
    m_currentNoiseMbps (0.0),
    m_client (nullptr),
    m_server (nullptr),
    m_serverAddr ()
{}

NoiseApp::~NoiseApp () {}

void
NoiseApp::SetPeers (Ptr<Node> client, Ptr<Node> server, Ipv4Address serverAddr)
{
  m_client     = client;
  m_server     = server;
  m_serverAddr = serverAddr;
}

void
NoiseApp::StartApplication ()
{
  if (!m_client || !m_server || m_serverAddr.IsAny ())
    {
      return;
    }

  const Time t_very_long = Seconds (1e9);

  if (m_scenario == "A")
    {
      const uint16_t port = m_udpPortBase;
      EnsureUdpSink (port);

      const std::string rate = std::to_string (m_A_rateMbps) + "Mbps";
      auto apps = MakeOnOff (rate, port,
                             "ns3::ConstantRandomVariable[Constant=1000000000.0]",
                             "ns3::ConstantRandomVariable[Constant=0.0]",
                             Seconds (0.0), t_very_long);
      m_apps.push_back (apps);
    }

  else if (m_scenario == "B")
    {
      const uint16_t port = m_udpPortBase;
      EnsureUdpSink (port);

      const std::string rate = std::to_string (m_B_rateMbps) + "Mbps";
      auto apps = MakeOnOff (rate, port,
                             "ns3::ConstantRandomVariable[Constant=1000000000.0]",
                             "ns3::ConstantRandomVariable[Constant=0.0]",
                             Seconds (m_B_startSec), t_very_long);
      m_apps.push_back (apps);
    }
    
  else if (m_scenario == "C")
    {
      const uint16_t port1 = m_udpPortBase;
      const uint16_t port2 = m_udpPortBase + 1;
      EnsureUdpSink (port1);
      EnsureUdpSink (port2);

      const std::string on  = "ns3::ConstantRandomVariable[Constant=" + std::to_string (m_C_periodSec) + "]";
      const std::string off = on;

      auto apps1 = MakeOnOff (std::to_string (m_C_rate1Mbps) + "Mbps", port1,
                              on, off, Seconds (0.0), t_very_long);
      m_apps.push_back (apps1);

      auto apps2 = MakeOnOff (std::to_string (m_C_rate2Mbps) + "Mbps", port2,
                              on, off, Seconds (m_C_periodSec), t_very_long);
      m_apps.push_back (apps2);
    }

  else if (m_scenario == "D")
    {
      const uint16_t port = m_udpPortBase;
      EnsureUdpSink (port);

      // Parse link rate and derive Poisson lambda
      const double linkRateMbps = ParseRateString (m_linkRate);
      const double lambda       = linkRateMbps * (m_D_ratePerc / 100.0);
      const uint32_t listSize    = static_cast<uint32_t> (m_simDurationSec / m_D_intervalSec) + 1;

      SetupDynamicPoissonNoise (port, lambda, listSize, linkRateMbps);
      // Start periodic logging aligned with TCPAgent tick
      if (m_noiseLogIntervalMs > 0.0)
        {
          m_noiseLogEvent = Simulator::ScheduleNow (&NoiseApp::LogNoiseTick, this);
        }      
    }    
}

void
NoiseApp::StopApplication ()
{
  if (m_noiseLogEvent.IsPending ())
    {
      Simulator::Cancel (m_noiseLogEvent);
    }
  if (m_noiseOs.is_open ())
    {
      m_noiseOs.close ();
    }
}

void
NoiseApp::EnsureUdpSink (uint16_t port)
{
  PacketSinkHelper sinkHelper ("ns3::UdpSocketFactory",
                               InetSocketAddress (Ipv4Address::GetAny (), port));
  ApplicationContainer sink = sinkHelper.Install (m_server);
  sink.Start (Seconds (0.0));
  sink.Stop  (Seconds (1e9));  
}

ApplicationContainer
NoiseApp::MakeOnOff (std::string rateStr, uint16_t dstPort,
                     std::string onTime, std::string offTime,
                     Time start, Time stop)
{
  OnOffHelper onoff ("ns3::UdpSocketFactory",
                     InetSocketAddress (m_serverAddr, dstPort));
  onoff.SetAttribute ("PacketSize", UintegerValue (m_udpPacketSize));
  onoff.SetAttribute ("DataRate",   DataRateValue (DataRate (rateStr)));
  onoff.SetAttribute ("OnTime",     StringValue (onTime));
  onoff.SetAttribute ("OffTime",    StringValue (offTime));

  ApplicationContainer apps = onoff.Install (m_client);
  apps.Start (start);
  apps.Stop  (stop);
  return apps;
}

void
NoiseApp::SetupDynamicPoissonNoise (uint16_t port, double lambda,
                                    uint32_t listSize, double maxRateMbps)
{
  // Generate a Poisson-distributed rate list (unit: Mbps)
  PoissonGenerator pg (m_D_randomSeed, lambda, listSize, maxRateMbps);
  pg.SaveToCSV ("poisson_noise_list.csv");

  // Always-on background flow
  const std::string on  = "ns3::ConstantRandomVariable[Constant=1000000000.0]";
  const std::string off = "ns3::ConstantRandomVariable[Constant=0.0]";

  const int initialRate = pg.GetValue (0);
  auto dynamic=CreateObject<PoissonUdpSource>();
  dynamic->peer=InetSocketAddress(m_serverAddr,port);dynamic->size=m_udpPacketSize;
  dynamic->rate=DataRate(std::to_string(initialRate)+"Mbps");
  m_client->AddApplication(dynamic);dynamic->SetStartTime(Seconds(0));dynamic->SetStopTime(Seconds(m_simDurationSec));
  Ptr<Application> appPtr=dynamic;
  m_currentNoiseMbps = initialRate;

  for (uint32_t i = 1; i < listSize; ++i)
    {
      const Time changeTime = Seconds (i * m_D_intervalSec);
      const int poissonValue = pg.GetValue (i);

      Simulator::Schedule (changeTime, &NoiseApp::SetNoiseRate, this, appPtr, poissonValue);
    }
}

void
NoiseApp::EnsureNoiseLogOpen ()
{
  if (m_noiseOs.is_open ())
    {
      return;
    }
  // std::ios::out truncates by default => overwrite each run
  m_noiseOs.open (m_noiseCsvName.c_str (), std::ios::out);
  m_noiseHeaderWritten = false;
}

void
NoiseApp::WriteNoiseHeaderIfNeeded ()
{
  if (m_noiseHeaderWritten)
    {
      return;
    }
  EnsureNoiseLogOpen ();
  if (!m_noiseOs.good ())
    {
      return;
    }
  m_noiseOs << "time_s,noise_mbps\n";
  m_noiseHeaderWritten = true;
}

void
NoiseApp::LogNoiseTick ()
{
  WriteNoiseHeaderIfNeeded ();
  if (m_noiseOs.good ())
    {
      m_noiseOs << std::fixed << std::setprecision (6)
                << Simulator::Now ().GetSeconds () << ","
                << m_currentNoiseMbps << "\n";
    }

  if (m_noiseLogIntervalMs > 0.0)
    {
      m_noiseLogEvent = Simulator::Schedule (MilliSeconds (m_noiseLogIntervalMs),
                                             &NoiseApp::LogNoiseTick, this);
    }
}

void
NoiseApp::SetNoiseRate (Ptr<Application> appPtr, int rateMbps)
{
  m_currentNoiseMbps = static_cast<double> (rateMbps);
  const std::string newRateStr = std::to_string (rateMbps) + "Mbps";
  DynamicCast<PoissonUdpSource>(appPtr)->ChangeRate(DataRate(newRateStr));
}


} // namespace ns3

