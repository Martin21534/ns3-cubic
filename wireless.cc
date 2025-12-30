#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/wifi-module.h"
#include "ns3/applications-module.h"
#include "ns3/flow-monitor-module.h" 
#include "ns3/netanim-module.h"   
#include "ns3/ssid.h"   

using namespace ns3;

NS_LOG_COMPONENT_DEFINE ("WifiMobilityTcpExample");

int main (int argc, char *argv[])
{
  // =========================================================
  // I. 參數配置與全局設定 (新增 TCP Cubic 設定)
  // =========================================================
  double simTime = 15.0; // 模擬時間 (秒)
  uint32_t numStations = 5; // 工作站 (Station) 數量 (模擬地面用戶)
  
  CommandLine cmd (__FILE__);
  cmd.AddValue ("simTime", "Simulation time in seconds", simTime);
  cmd.AddValue ("numStations", "Number of Wi-Fi stations", numStations);
  cmd.Parse (argc, argv);
  
  // *** 1. 設置 TCP 協議為 Cubic ***
  Config::SetDefault ("ns3::TcpL4Protocol::SocketType", StringValue ("ns3::TcpCubic"));
  // 設置 MSS (Maximum Segment Size)
  Config::SetDefault ("ns3::TcpSocket::SegmentSize", UintegerValue (1448)); 

  // =========================================================
  // II. 拓撲建構：AP, Station, 堆疊安裝 (與原程式碼相同)
  // =========================================================

  NodeContainer staNodes;
  staNodes.Create (numStations);
  NodeContainer apNode;
  apNode.Create (1);

  InternetStackHelper stack;
  stack.Install (apNode);
  stack.Install (staNodes);

  // =========================================================
  // III. Wi-Fi 設置與通道配置 (與原程式碼相同)
  // =========================================================

  WifiHelper wifi;
  wifi.SetStandard (WIFI_STANDARD_80211n);
  wifi.SetRemoteStationManager ("ns3::AarfWifiManager");

  YansWifiPhyHelper wifiPhy;
  YansWifiChannelHelper wifiChannel = YansWifiChannelHelper::Default ();
  
  wifiChannel.AddPropagationLoss ("ns3::LogDistancePropagationLossModel",
                                 "Exponent", DoubleValue (3.0), 
                                 "ReferenceLoss", DoubleValue (40.0));
  
  wifiPhy.SetChannel (wifiChannel.Create ());

  WifiMacHelper wifiMac;

  // Station (Client)
  NetDeviceContainer staDevices;
  wifiMac.SetType ("ns3::StaWifiMac", 
                   "Ssid", SsidValue ("LeoTestNetwork"), 
                   "ActiveProbing", BooleanValue (false));
  staDevices = wifi.Install (wifiPhy, wifiMac, staNodes);

  // AP (Access Point)
  NetDeviceContainer apDevice;
  wifiMac.SetType ("ns3::ApWifiMac", 
                   "Ssid", SsidValue ("LeoTestNetwork"));
  apDevice = wifi.Install (wifiPhy, wifiMac, apNode);

  // =========================================================
  // IV. 移動性配置 (與原程式碼相同)
  // =========================================================
  
  MobilityHelper mobility;
  
  // AP (固定在中心點)
  mobility.SetMobilityModel ("ns3::ConstantPositionMobilityModel");
  mobility.Install (apNode);
  apNode.Get(0)->GetObject<MobilityModel>()->SetPosition (Vector (0.0, 0.0, 0.0));

  // Station (隨機移動模型)
  mobility.SetMobilityModel ("ns3::RandomWalk2dMobilityModel",
                             "Bounds", RectangleValue (Rectangle (-50, 50, -50, 50)),
                             "Distance", DoubleValue (5.0),
                             "Speed", StringValue ("ns3::ConstantRandomVariable[Constant=1.5]"));
  mobility.Install (staNodes);

  // =========================================================
  // V. IP 地址分配與應用程式 (改用 TCP BulkSend)
  // =========================================================
  
  Ipv4AddressHelper ipv4;
  ipv4.SetBase ("10.1.1.0", "255.255.255.0");
  ipv4.Assign (apDevice); 
  Ipv4InterfaceContainer staInterfaces = ipv4.Assign (staDevices); 

  // AP 的 IP 是 10.1.1.1
  Ipv4Address apIp = apNode.Get(0)->GetObject<Ipv4>()->GetAddress(1, 0).GetLocal();
  uint16_t port = 9;
  
  // *** 2a. 接收端 (Sink) 在 AP (n0), 使用 TCP Socket ***
  PacketSinkHelper sink ("ns3::TcpSocketFactory", 
                         InetSocketAddress (Ipv4Address::GetAny (), port));
  ApplicationContainer sinkApp = sink.Install (apNode);
  sinkApp.Start (Seconds (0.0));
  sinkApp.Stop (Seconds (simTime));

  // *** 2b. 發送端 (Source) 在 StaNode.Get(0) (n1), 使用 BulkSend (TCP) ***
  BulkSendHelper source ("ns3::TcpSocketFactory", 
                         InetSocketAddress (apIp, port)); // 目標 AP IP
  source.SetAttribute ("MaxBytes", UintegerValue (0)); // 0 代表無限發送
  source.SetAttribute ("SendSize", UintegerValue (1024)); // 每次發送 1024 bytes
  
  ApplicationContainer sourceApp = source.Install (staNodes.Get (0)); 
  sourceApp.Start (Seconds (1.0));
  sourceApp.Stop (Seconds (simTime));

  // =========================================================
  // VI. 運行與追蹤 (與原程式碼相同)
  // =========================================================
  
  FlowMonitorHelper flowHelper;
  Ptr<FlowMonitor> flowMonitor = flowHelper.InstallAll ();
  
  AnimationInterface anim ("wifi-mobility-tcp.xml");
  anim.SetStartTime (Seconds (0.0));

  Simulator::Stop (Seconds (simTime + 1.0));
  Simulator::Run ();
  
  flowMonitor->Checkpoint (Seconds (simTime));
  flowMonitor->SerializeToXmlFile ("wifi-mobility-tcp-flow.xml", true, true);

  Simulator::Destroy ();

  return 0;
}