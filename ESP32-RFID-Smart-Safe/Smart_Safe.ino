
#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <SPI.h>
#include <MFRC522.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

const char* ssid = "POCOX3";
const char* password = "mayank123";


#define RFID_SS 5
#define RFID_RST 22
#define LOCK_PIN 4
#define LED_PIN 13
#define HALL_SENSOR 15
#define BUZZER 12



MFRC522 rfid(RFID_SS, RFID_RST);
WebServer server(80);
WebSocketsServer webSocket(81);
void webSocketEvent(uint8_t num, WStype_t type, uint8_t * payload, size_t length);

const String authorizedTags[] = {"CBFC3802", "0447382A471A90"};
const String googleScriptURL = "https://script.google.com/macros/s/AKfycbyMxJ0_0wE3DR_d_LrsU5ILez7fdCV9f96eiaVCUsyXLt5wItB1QSgLToGYfOeCIW2d/exec?name=";

bool rfidEnabled = false;
String hallStatus = "lock";
int ledBrightness = 0;

char webpage[] = R"=====(
<!DOCTYPE html>
<html>
<head>
<style>
  body {
    font-family: 'Segoe UI', sans-serif;
    background-color: #1E1E2F;
    color: #E0E0E0;
    text-align: center;
    padding: 30px;
  }

  h1 {
    color: #ffffff;
    margin-bottom: 20px;
    font-weight: 600;
  }

  p {
    font-size: 18px;
    margin: 10px 0;
    color: #aaa;
  }

  span {
    color: #00BFFF;
    font-weight: bold;
  }

  button {
    background: #2A2A3B;
    color: #ffffff;
    border: none;
    padding: 14px 30px;
    margin: 10px;
    font-size: 16px;
    border-radius: 12px;
    cursor: pointer;
    box-shadow: 4px 4px 12px #14141f, -4px -4px 12px #2c2c40;
    transition: all 0.3s ease;
  }

  button:hover {
    background: #00BFFF;
    color: #000;
    box-shadow: 0 0 12px #00BFFF;
  }

  input[type=range] {
    width: 60%;
    margin: 30px auto;
    display: block;
    height: 6px;
    background: #3a3a50;
    border-radius: 8px;
    outline: none;
    -webkit-appearance: none;
  }

  input[type=range]::-webkit-slider-thumb {
    -webkit-appearance: none;
    appearance: none;
    width: 24px;
    height: 24px;
    background: #00BFFF;
    border: none;
    border-radius: 50%;
    box-shadow: 0 0 10px #00BFFF;
    cursor: pointer;
  }

  input[type=range]::-moz-range-thumb {
    width: 24px;
    height: 24px;
    background: #00BFFF;
    border: none;
    border-radius: 50%;
    box-shadow: 0 0 10px #00BFFF;
    cursor: pointer;
  }

</style>

<script>
var Socket;
function init() {
  Socket = new WebSocket('ws://' + window.location.hostname + ':81/');
  Socket.onmessage = function(event){
    var data = event.data.split(',');
    document.getElementById("status").innerHTML = data[0].split(':')[1];
    document.getElementById("rfidStatus").innerHTML = data[1].split(':')[1];
    document.getElementById("ledStatus").innerHTML = data[2].split(':')[1];
  }
}
function toggleled(){ Socket.send("toggleled"); }
function togglelock(){ Socket.send("togglelock"); }
function togglerfid(){ Socket.send("togglerfid"); }
function sendBrightness(){ Socket.send("#"+document.getElementById("brightness").value); }
</script>

</head>
<body onload="init()">
  <h1>Safe Control</h1>
  <p>The safe is <span id="status">lock</span></p>
  <button onclick="togglelock()">Lock/Unlock</button>
  <button onclick="togglerfid()">Toggle RFID</button>
  <button onclick="toggleled()">Toggle LED</button>
  <input type="range" min="0" max="1023" value="512" id="brightness" oninput="sendBrightness()" />
  <p>The RFID is <span id="rfidStatus">off</span></p>
  <p>The LED is <span id="ledStatus">off</span></p>
  <br>
  <button onclick="window.open('https://docs.google.com/spreadsheets/d/1FsYykbbSdFqbBIexYVx1W_Cq-Xjy-CAmFbxrv6Y0P-Y/edit?usp=drivesdk', '_blank')">View Access Log</button>
</body>
</html>

)=====";

void setup() {
  Serial.begin(115200);
  WiFi.begin(ssid, password);
  
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("");
  Serial.println("Connected..!");
 
  Serial.print("Current ESP32 IP: ");
  Serial.println(WiFi.localIP());
  Serial.print("Gateway (router) IP: ");
  Serial.println(WiFi.gatewayIP());
  Serial.print("Subnet Mask: " );
  Serial.println(WiFi.subnetMask());
  Serial.print("Primary DNS: ");
  Serial.println(WiFi.dnsIP(0));
  Serial.print("Secondary DNS: ");
  Serial.println(WiFi.dnsIP(1));
  Serial.println("\nConnected to WiFi");
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());

  pinMode(LOCK_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  pinMode(HALL_SENSOR, INPUT);
  pinMode(BUZZER, OUTPUT);
  ledcAttach(LED_PIN, 5000,8);
  digitalWrite(BUZZER,LOW);
  digitalWrite(LOCK_PIN,HIGH);
  SPI.begin();
  rfid.PCD_Init();

  server.on("/", []() {
    server.send(200, "text/html", webpage);
  });
  server.begin();
  webSocket.begin();
  webSocket.onEvent(webSocketEvent);
}

void loop() {
  server.handleClient();
  webSocket.loop();

  hallStatus = digitalRead(HALL_SENSOR) == HIGH ? "unlock" : "lock";

  if (rfidEnabled && rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
    String uid = "";
    for (byte i = 0; i < rfid.uid.size; i++) {
      uid += String(rfid.uid.uidByte[i] < 0x10 ? "0" : "");
      uid += String(rfid.uid.uidByte[i], HEX);
    }
    uid.toUpperCase();
    Serial.println("Scanned UID: " + uid);

    bool authorized = false;
    for (String tag : authorizedTags) {
      if (uid == tag) {
        authorized = true;
        break;
      }
    }

    if (authorized) {
      Serial.println("Access Granted");
      digitalWrite(LOCK_PIN, LOW);
      delay(2500);
      digitalWrite(LOCK_PIN, HIGH);

      // Send UID to Google Sheets
      if (WiFi.status() == WL_CONNECTED) {
        WiFiClientSecure client;
        client.setInsecure();
        HTTPClient https;
        String url = googleScriptURL + uid;
        if (https.begin(client, url)) {
          int httpCode = https.GET();
          Serial.println("Google Sheet Response Code: " + String(httpCode));
          https.end();
        } else {
          Serial.println("Connection to Google Script failed");
        }
      }
    } else {
      Serial.println("Access Denied");
      digitalWrite(BUZZER,HIGH);
      delay(3000);
      digitalWrite(BUZZER,LOW);
    }
    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
  }

  String msg = "hallStatus:" + hallStatus + ",rfidStatus:" + (rfidEnabled ? "on" : "off") + ",ledStatus:" + (ledBrightness > 0 ? "on" : "off");
  webSocket.broadcastTXT(msg);
}

void webSocketEvent(uint8_t num, WStype_t type, uint8_t * payload, size_t length) {
  if (type == WStype_TEXT) {
    String data = (const char*)payload;
    if (data == "togglelock") {
      digitalWrite(LOCK_PIN, LOW);
      delay(2500);
      digitalWrite(LOCK_PIN, HIGH);
    } else if (data == "toggleled") {
      ledBrightness = (ledBrightness == 0) ? 255 : 0;
      ledcWrite(LED_PIN, ledBrightness);
    } else if (data == "togglerfid") {
      rfidEnabled = !rfidEnabled;
    } else if (data.startsWith("#")) {
      int brightness = data.substring(1).toInt();
      ledBrightness = map(brightness, 0, 1023, 0, 255);
      ledcWrite(LED_PIN, ledBrightness);
    }
  }
}
