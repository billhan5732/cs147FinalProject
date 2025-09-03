#include <Arduino.h>
#include "Wire.h"
#include "DHTesp.h"

#include "DHT20.h"
#include "Adafruit_Sensor.h"

#include <DHT.h>
#include <DHT_U.h>

#include <WiFi.h>
#include <HTTPClient.h>



#define WIFI_SSID "Bills Phone"//"PlazaVerde-MyCampusNet"
#define WIFI_PASSWORD "han6264586685" //"Green-LosAlamitos-73?"
#define scriptURL "https://script.google.com/macros/s/AKfycbxE0dYex1gBkmdjAhJ4RWvLqskqJyrHonXsbhWcB3tIh8JWQn0A77EUkYrDqIddDVL7/exec"



// put function declarations here:
#define TEMP_PIN 38
#define SCL 22
#define SDA 21
#define LED_PIN 2
#define BUZZER_PIN 27 //DOUBLE CHECK
#define PHOTO_RESISTOR_PIN 36

#define LEDC_CHANNEL 0
#define LEDC_BASE_FREQ 2000

int timer = 0;
int prevMillis = 0;
int buzzerFreq = 0;

DHT20 DHT(&Wire1);


bool emailSent = false;
float overallChangeTemp = 0.10, overallChangeHumidity = 0.5, overallChangeLight = 0.75;//thresholds for overall change in initial readings as a percentage change
//spike reading thresholds found later
float spikeTempThresh = 1, spikeHumThresh = 0.1, spikeLightThresh = 0.2;

static float lastTemp, initTemp;// = temp;
static float lastHumidity, initHum;// = humidity;
static float lastLight, initLight;// = light;
static bool firstRun = true;

int lastRecord = 0;

void setup() {
  // put your setup code here, to run once:
  Serial.begin(9600);
  Wire1.begin(21, 22); // SDA, SCL

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  ledcSetup(LEDC_CHANNEL, LEDC_BASE_FREQ, 8);
  ledcAttachPin(BUZZER_PIN, LEDC_CHANNEL);

  while (!DHT.begin()){
    Serial.println("DHT20 not found!");
  }
  Serial.println("DHT20 Found!");



  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while(WiFi.status() != WL_CONNECTED){
    delay(500);
    Serial.print(".");
    Serial.print(WiFi.status());
  }

  Serial.println("");
  Serial.println("Wifi connected");

  
}

bool anomalyDetected(float temp, float humidity, float light){
  


  if (firstRun) {
    // On the very first call, we are just initialializing the values
    lastTemp = temp;
    initTemp = temp;
    lastHumidity = humidity;
    initHum = humidity;
    lastLight = light;
    initLight = light;
    firstRun = false;
    
    return false;
  }


  // we are Computing the rate of change which id the absolute difference per loop cycle
  float deltaTemp = fabs(temp - lastTemp);
  float deltaHumidity = fabs(humidity - lastHumidity) / fabs(lastHumidity);
  float deltaLight = fabs(light - lastLight) / fabs(lastLight);


  // Update stored values for next call
  lastTemp = temp;
  lastHumidity = humidity;
  lastLight = light;


  // Thresholds for anomaly detection .... we can also adjust that
  if (deltaTemp > spikeTempThresh){
    Serial.println("Spike in Temp");
    return true;
  }       // anomaly will detected if temperature jumped >3°C in one cycle
  if (deltaHumidity > spikeHumThresh){
    Serial.println("Spike in Humidity");
    return true;
  }  // anomaly will be detected if Humidity jumped >5%
  if (deltaLight > spikeLightThresh){
    Serial.println("Spike in Light");
    return true;
  }     // Light changed >20% suddenly

  //overall changes
  if ( (fabs(temp-initTemp) / initTemp ) > overallChangeTemp){
    Serial.println("Overall Threshold Crossed: Temp");
    return true;
  }

  if ( (fabs(humidity-initHum) / initHum ) > overallChangeHumidity){
    Serial.println("Overall Threshold Crossed: Humidity");
    return true;
  }

  if ( (fabs(light-initLight) / initLight ) > overallChangeLight){
    Serial.println("Overall Threshold Crossed: Light");
    return true;
  }

  return false;

}

void recordDataOntoSheet(float temp, float humidity, float light, bool alert){
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    http.begin(scriptURL);
    http.addHeader("Content-Type", "application/json");

    // Example sensor readings (replace with real sensors)
    /*
    
    
                     char payload[128];
    snprintf(payload, sizeof(payload),
            "{\"temp\":%.2f,\"humidity\":%.2f,\"light\":%.2f,\"anom\":%d}",
            temp, humidity, light, alert ? 1 : 0);
    String payloadStr = String(payload);
    */
   String payload = "{\"temp\":" + String(temp) +
                 ",\"humidity\":" + String(humidity) +
                 ",\"light\":" + String(light) + 
                 ",\"anom\":" + (alert ? "true" : "false") + "}";
    

    int httpResponseCode = http.POST(payload);
    Serial.printf("HTTP Response Code: %d\n", httpResponseCode);
    Serial.println("Server reply: " + http.getString());

    http.end();
  }
}

void alert_anomaly(bool anomalyDetected){



  if (anomalyDetected){
    //digitalWrite(LED_PIN, HIGH);
    //ledcWriteTone(LEDC_CHANNEL, 50);
    
    
    bool toggleFlip = timer > 500;
    if(toggleFlip)
    {
      digitalWrite(LED_PIN, !digitalRead(LED_PIN));
      buzzerFreq = (buzzerFreq - 50 ) * -1; //toggle 50, 0, 50, 0 ...
      ledcWriteTone(LEDC_CHANNEL, buzzerFreq);
      timer = 0;
    }

    if(!emailSent)
    {
      //sendEmailAlert();
      emailSent = true;
    }

    
    
  }
  else{
    timer = 0;
    ledcWriteTone(LEDC_CHANNEL, 0);
    digitalWrite(LED_PIN, LOW);
  }
  
}



void loop() {

  timer += millis() - prevMillis;
  prevMillis = millis();

  //Serial.print("DHT20, \t");
  int status = DHT.read();
  if(status != DHT20_OK){
    Serial.println("DHT reading NOT ok");
    //return;
  }else{
    float humidity = DHT.getHumidity();
    float temp = DHT.getTemperature();

    float light = analogRead(PHOTO_RESISTOR_PIN);

    //Serial.print(DHT.getHumidity(), 1);
    //Serial.print(",\t");
    //Serial.println(DHT.getTemperature(), 1);
    bool anom = anomalyDetected(temp,humidity,light);

    alert_anomaly( anom  );

    if (anom){
      if (millis() - lastRecord > 15000){ //record for ecvery 15 seconds when anomaly detected
        recordDataOntoSheet(temp,humidity,light, anom);
        lastRecord = millis();
      }
      
    }else{
      if (millis() - lastRecord > 30*1000){ //record normal non anomaly for records every 5 minutes (30 seconds for testing)
        recordDataOntoSheet(temp,humidity,light,anom);
        lastRecord = millis();
      }
    }


  }

  delay(1000);
  // put your main code here, to run repeatedly:
}

