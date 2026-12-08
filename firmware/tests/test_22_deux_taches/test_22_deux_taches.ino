// Test 22 : deux taches separees, moteurs d'un cote, reseau de l'autre (option 3, choisie a essayer le 7 decembre).
// Programme complet. Base : test_21 (meme montage, memes sujets MQTT, meme page, meme commande 14).
//
// Constat du test 21 (T13, retroaction RT8) : quand le serveur MQTT ne repond plus, chaque tentative
//   de reconnexion fige le programme 3,0 s (3002 a 3003 ms, 14 tentatives) ; pendant ce temps,
//   aucun paquet ne part vers le Sabertooth ([TROU] de 3002 a 3089 ms).
//
// Organisation :
//   - Tache MOTEURS = loop(), coeur 1 : un paquet toutes les 100 ms, verification de la perte
//     de liaison (1 s), arret, commandes du moniteur serie. Elle n'utilise jamais le reseau.
//   - Tache RESEAU, coeur 0 (celui du Wi-Fi) : Wi-Fi, connexion MQTT (peut bloquer 3 s),
//     reception des commandes et des signes de vie, envoi de l'etat.
//   - Les deux taches partagent seulement : vitesse demandee, mode, heure de la derniere commande,
//     heure du dernier signe de vie, "MQTT connecte" et "etat a publier". Les lectures et ecritures
//     groupees sont protegees par un verrou (portMUX).
//   - Minuterie de surveillance (10 s) sur les DEUX taches : si l'une se fige, l'ESP32 redemarre.
//
// Ce que l'essai doit montrer (roues en l'air, latch 20 %) :
//   1. Reseau de la VM coupe (variante B) : arret en environ 1 s, tentatives toujours de 3 s,
//      mais AUCUNE ligne [TROU] : les paquets continuent toutes les 100 ms.
//   2. "bloquer_reseau" dans le moniteur serie : la tache reseau se fige ; la tache moteurs voit
//      la perte de liaison et arrete en environ 1 s, sans [TROU] ; redemarrage 10 s plus tard.
//   3. "bloquer" : la tache moteurs se fige ; le Sabertooth arrete seul en environ 1 s (commande 14) ;
//      redemarrage 10 s plus tard.
//   4. Marche normale : latch et maintenu comme avant.
//
// Montage : montage A, le meme que les tests 11, 12, 16 et 17.
//   - Sabertooth, interrupteurs B B B H H H (mode paquets, adresse 128, 3 en bas : coupure lithium a 9,0 V), 9600 bauds.
//   - S1 : GPIO 18 -> 10 kOhm -> base du 2N3904 ; collecteur -> S1 et 10 kOhm vers 5V ; emetteur -> 0 V commun.
//   - S2 : 2N3904, emetteur au 0 V commun, collecteur a S2, 10 kOhm de S2 vers 5V, 4,7 kOhm de la base vers 5V,
//          GPIO 19 directement sur la base. GPIO 19 en sortie a 0 V = roues debloquees.
//          GPIO 19 libre (ESP32 eteinte, debranchee ou en redemarrage) = S2 a 0 V = arret.
//          GPIO 19 n'est JAMAIS mise a l'etat haut (aucune resistance entre la broche et la base).
//   - GPIO 23 et GPIO 13 : rien de branche, sauf les sondes de l'oscilloscope.
//     GPIO 13 est libre tant que la carte memoire ne sert pas.
//   - Roues EN L'AIR. Pile a portee de main.
//
// secrets.h : copier a cote de ce fichier celui du test 17 (il n'est jamais publie).

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <esp_task_wdt.h>
#include "secrets.h"

const char *VERSION_PROGRAMME = "2026-12-07-test22";

const int PIN_TX = 18;                        // vers S1, par le transistor
const int PIN_S2 = 19;                        // arret de securite (jamais a l'etat haut)
const int PIN_SIGNE = 23;                     // oscilloscope voie 1 : change d'etat a chaque signe de vie
const int PIN_ARRET = 13;                     // oscilloscope voie 2 : 3,3 V quand l'ordre d'arret part
const byte ADRESSE = 128;                     // adresse du mode paquets
const int DATA_MAX = 40;                      // octet de vitesse pour 100 % (0..127 possible)
const byte DELAI_SERIE = 10;                  // commande 14 du Sabertooth : 10 x 100 ms = 1 s sans paquet = arret

const char *RACINE = "rover/rover-01";
const unsigned long DELAI_HOLD_MS = 500;      // hold : arret 0,5 s apres la derniere commande
const unsigned long DELAI_LIEN_MS = 1000;     // arret 1 s apres le dernier signe de vie (exigence 2)
const unsigned long PERIODE_PAQUET_MS = 100;
const unsigned long PERIODE_STATUT_MS = 2000;

WiFiClient reseau;
PubSubClient mqtt(reseau);                    // utilise UNIQUEMENT par la tache reseau

char topicDrive[64], topicHb[64], topicStatus[64], topicOnline[64];

// ----- Valeurs partagees entre les deux taches -----
portMUX_TYPE verrou = portMUX_INITIALIZER_UNLOCKED;
volatile int vitesseVoulue = 0;               // 0..100, demandee par la page
volatile bool modeMaintenu = true;            // true = hold, false = latch
volatile unsigned long tDerniereCommande = 0;
volatile unsigned long tDernierSigne = 0;
volatile bool mqttConnecte = false;           // ecrit par la tache reseau, lu par la tache moteurs
volatile bool statutAPublier = false;         // demande de la tache moteurs a la tache reseau
volatile bool figerReseau = false;            // commande "bloquer_reseau"
volatile int vitesseEnvoyee = -1;             // lue par la tache reseau pour l'etat
volatile bool lienVivant = false;

// ----- Tache moteurs seulement -----
unsigned long tDernierPaquet = 0;
int nbArrets = 0;                             // pertes de liaison depuis le demarrage
unsigned long delaiMin = 0, delaiMax = 0;     // delais mesures (ms)
String ligneSerie = "";                       // commandes "bloquer" et "bloquer_reseau"
bool arretAAfficher = false;                  // la ligne [ARRET] est ecrite apres l'envoi du paquet
unsigned long arretSigne = 0, arretOrdre = 0, arretDelai = 0;

// ----- Tache reseau seulement -----
unsigned long tStatut = 0;
unsigned long tTentativeMqtt = 0;
bool etatSigne = false;                       // etat de GPIO 23

const char *causeRedemarrage() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return "poweron";
    case ESP_RST_EXT:       return "ext";
    case ESP_RST_SW:        return "software";
    case ESP_RST_PANIC:     return "panic";
    case ESP_RST_INT_WDT:   return "watchdog_int";
    case ESP_RST_TASK_WDT:  return "watchdog_task";
    case ESP_RST_WDT:       return "watchdog";
    case ESP_RST_BROWNOUT:  return "brownout";
    default:                return "autre";
  }
}

byte octetVitesse(int vitesse) {
  return (byte)(vitesse * DATA_MAX / 100);
}

byte sommeControle(byte cmd, byte data) {
  return (ADRESSE + cmd + data) & 0x7F;
}

void paquet(byte cmd, byte data) {
  Serial1.write(ADRESSE);
  Serial1.write(cmd);
  Serial1.write(data);
  Serial1.write(sommeControle(cmd, data));
}

// Envoie la vitesse (0..100 %) aux deux moteurs, vers l'avant : commande 0 = moteur 1, commande 4 = moteur 2.
void envoyerVitesse(int vitesse) {
  byte data = octetVitesse(vitesse);
  Serial1.write(170);                         // renvoye avec chaque paquet
  paquet(0, data);
  paquet(4, data);
}

void afficherPaquets(const char *raison, int vitesse) {
  byte data = octetVitesse(vitesse);
  Serial.printf("[%lu ms] [PAQUETS] %s : vitesse %d %% -> octet %d/127 | envoye : 170 | M1 : %d %d %d %d | M2 : %d %d %d %d\n",
                millis(), raison, vitesse, data,
                ADRESSE, 0, data, sommeControle(0, data),
                ADRESSE, 4, data, sommeControle(4, data));
}

// =====================================================================
// TACHE RESEAU (coeur 0)
// =====================================================================

void publierStatut() {
  if (!mqtt.connected()) return;
  StaticJsonDocument<320> doc;
  doc["version"] = VERSION_PROGRAMME;
  doc["uptime"] = millis() / 1000;
  doc["reset"] = causeRedemarrage();
  doc["network"] = "wifi";
  doc["rssi"] = WiFi.RSSI();
  doc["link"] = lienVivant ? "ok" : "lost";
  doc["speed"] = vitesseEnvoyee < 0 ? 0 : vitesseEnvoyee;
  doc["mode"] = modeMaintenu ? "hold" : "latch";
  char tampon[320];
  serializeJson(doc, tampon);
  mqtt.publish(topicStatus, tampon);
}

// Un signe de vie (ou une commande) vient d'arriver : on note l'heure et on bascule GPIO 23.
void signeDeVie(unsigned long maintenant) {
  portENTER_CRITICAL(&verrou);
  tDernierSigne = maintenant;
  portEXIT_CRITICAL(&verrou);
  etatSigne = !etatSigne;
  digitalWrite(PIN_SIGNE, etatSigne ? HIGH : LOW);
}

void surMessage(char *topic, byte *payload, unsigned int longueur) {
  unsigned long maintenant = millis();

  if (strcmp(topic, topicHb) == 0) {          // signe de vie
    signeDeVie(maintenant);
    return;
  }
  if (strcmp(topic, topicDrive) != 0) return;

  StaticJsonDocument<128> doc;
  if (deserializeJson(doc, payload, longueur)) {
    Serial.println("[CMD] JSON invalide, ignore");
    return;
  }
  int vitesse = doc["speed"] | -1;
  const char *mode = doc["mode"] | "hold";
  bool modeValide = (strcmp(mode, "hold") == 0 || strcmp(mode, "latch") == 0);
  if (vitesse < 0 || vitesse > 100 || !modeValide) {
    Serial.println("[CMD] speed (0..100) ou mode (hold/latch) invalide, ignore");
    return;
  }
  bool maintenu = (strcmp(mode, "hold") == 0);
  portENTER_CRITICAL(&verrou);
  bool nouvelle = (vitesse != vitesseVoulue) || (modeMaintenu != maintenu);
  vitesseVoulue = vitesse;
  modeMaintenu = maintenu;
  tDerniereCommande = maintenant;
  portEXIT_CRITICAL(&verrou);
  signeDeVie(maintenant);                     // une commande prouve aussi que le lien est vivant

  if (!maintenu || nouvelle) {
    Serial.printf("[%lu ms] [CMD] recue : mode %s, vitesse %d %%\n", maintenant, mode, vitesse);
    afficherPaquets("commande", vitesse);
  }
}

void connecterMqtt() {
  if (WiFi.status() != WL_CONNECTED || mqtt.connected()) return;
  unsigned long maintenant = millis();
  if (tTentativeMqtt != 0 && maintenant - tTentativeMqtt < 2000) return;
  tTentativeMqtt = maintenant;

  Serial.printf("[%lu ms] [MQTT] connexion... (tache reseau)\n", maintenant);
  bool ok = mqtt.connect("rover-01-moteurs", MQTT_USER, MQTT_PASS, topicOnline, 0, true, "false");
  unsigned long duree = millis() - maintenant;          // seule la tache reseau attend pendant ce temps
  if (ok) {
    Serial.printf("[%lu ms] [MQTT] OK, tentative de %lu ms\n", millis(), duree);
    mqtt.publish(topicOnline, "true", true);
    mqtt.subscribe(topicDrive);
    mqtt.subscribe(topicHb);
    portENTER_CRITICAL(&verrou);
    vitesseVoulue = 0;                        // apres une (re)connexion, rien ne repart seul
    portEXIT_CRITICAL(&verrou);
  } else {
    Serial.printf("[%lu ms] [MQTT] echec, code %d, tentative de %lu ms\n", millis(), mqtt.state(), duree);   // -2 = injoignable
  }
}

void tacheReseau(void *parametre) {
  esp_task_wdt_add(NULL);                     // la tache reseau est aussi surveillee (10 s)
  bool wifiAvant = false;
  for (;;) {
    esp_task_wdt_reset();

    if (figerReseau) {
      Serial.printf("[%lu ms] [BLOCAGE] tache reseau figee volontairement ; la tache moteurs continue ; redemarrage attendu dans 10 s\n", millis());
      for (;;) { vTaskDelay(pdMS_TO_TICKS(1000)); }      // plus de esp_task_wdt_reset()
    }

    bool wifiMaintenant = (WiFi.status() == WL_CONNECTED);
    if (wifiMaintenant != wifiAvant) {
      wifiAvant = wifiMaintenant;
      if (wifiMaintenant) Serial.printf("[%lu ms] [WIFI] connecte, rssi %d\n", millis(), WiFi.RSSI());
      else Serial.printf("[%lu ms] [WIFI] deconnecte\n", millis());
    }

    connecterMqtt();
    mqtt.loop();
    mqttConnecte = mqtt.connected();

    if (statutAPublier || millis() - tStatut >= PERIODE_STATUT_MS) {
      statutAPublier = false;
      tStatut = millis();
      publierStatut();
    }
    vTaskDelay(pdMS_TO_TICKS(5));             // laisse le coeur 0 au Wi-Fi
  }
}

// =====================================================================
// TACHE MOTEURS (loop, coeur 1) : n'utilise jamais le reseau
// =====================================================================

// Vitesse reellement permise : zero sans broker, sans commande recente (hold) ou sans signe de vie (latch).
int vitessePermise() {
  portENTER_CRITICAL(&verrou);                // copie coherente des valeurs partagees
  unsigned long signe = tDernierSigne;
  unsigned long commande = tDerniereCommande;
  int voulue = vitesseVoulue;
  bool maintenu = modeMaintenu;
  portEXIT_CRITICAL(&verrou);
  unsigned long maintenant = millis();        // lu APRES la copie : jamais plus ancien que le dernier signe

  bool lien = (maintenant - signe <= DELAI_LIEN_MS);
  if (lien != lienVivant) {
    lienVivant = lien;
    if (!lien) {
      digitalWrite(PIN_ARRET, HIGH);          // oscilloscope voie 2 : l'ordre d'arret part maintenant
      unsigned long delai = maintenant - signe;
      nbArrets++;
      if (nbArrets == 1 || delai < delaiMin) delaiMin = delai;
      if (nbArrets == 1 || delai > delaiMax) delaiMax = delai;
      arretAAfficher = true;                  // affiche apres l'envoi du paquet d'arret
      arretSigne = signe; arretOrdre = maintenant; arretDelai = delai;
      portENTER_CRITICAL(&verrou);
      vitesseVoulue = 0;                      // la commande est oubliee : il faut un nouvel ordre
      portEXIT_CRITICAL(&verrou);
    } else {
      digitalWrite(PIN_ARRET, LOW);
      Serial.printf("[%lu ms] [LIEN] ok\n", maintenant);
      statutAPublier = true;
    }
  }
  if (!mqttConnecte) {
    portENTER_CRITICAL(&verrou);
    vitesseVoulue = 0;
    portEXIT_CRITICAL(&verrou);
    return 0;
  }
  if (!lien) return 0;
  if (maintenu && (maintenant - commande > DELAI_HOLD_MS)) return 0;
  return voulue;
}

// Commandes du moniteur serie : "bloquer" (fige la tache moteurs) et "bloquer_reseau" (fige la tache reseau).
void lireMoniteurSerie() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      ligneSerie.trim();
      if (ligneSerie == "bloquer") {
        Serial.printf("[%lu ms] [BLOCAGE] tache moteurs figee volontairement ; le Sabertooth doit arreter seul (1 s) ; redemarrage attendu dans 10 s\n", millis());
        Serial.flush();
        while (true) { }                      // plus de esp_task_wdt_reset() : la minuterie redemarre l'ESP32
      }
      if (ligneSerie == "bloquer_reseau") {
        figerReseau = true;
      }
      ligneSerie = "";
    } else if (ligneSerie.length() < 20) {
      ligneSerie += c;
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n[ROVER] test 22 : deux taches separees (moteurs sur le coeur 1, reseau sur le coeur 0)");
  Serial.printf("[ROVER] version %s, dernier redemarrage : %s\n", VERSION_PROGRAMME, causeRedemarrage());

  pinMode(PIN_S2, INPUT);                                  // S2 en arret
  pinMode(PIN_SIGNE, OUTPUT);
  digitalWrite(PIN_SIGNE, LOW);
  pinMode(PIN_ARRET, OUTPUT);
  digitalWrite(PIN_ARRET, LOW);

  Serial1.begin(9600, SERIAL_8N1, -1, PIN_TX, true);
  delay(100);
  Serial1.write(170);
  paquet(14, DELAI_SERIE);                                 // delai de securite serie : 1 s sans paquet = arret
  Serial.printf("[ROVER] commande 14 envoyee au Sabertooth : delai de securite serie %d x 100 ms\n", DELAI_SERIE);
  Serial.println("[ROVER] ordres d'arret pendant 1 s, S2 encore en arret");
  for (int t = 0; t < 1000; t += 100) { paquet(0, 0); paquet(4, 0); delay(100); }
  pinMode(PIN_S2, OUTPUT);                                 // roues debloquees
  digitalWrite(PIN_S2, LOW);
  Serial.println("[ROVER] S2 relache : roues debloquees, vitesse 0");

  snprintf(topicDrive, sizeof(topicDrive), "%s/cmd/drive", RACINE);
  snprintf(topicHb, sizeof(topicHb), "%s/cmd/hb", RACINE);
  snprintf(topicStatus, sizeof(topicStatus), "%s/status", RACINE);
  snprintf(topicOnline, sizeof(topicOnline), "%s/online", RACINE);

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(surMessage);
  mqtt.setKeepAlive(5);
  mqtt.setBufferSize(512);

  esp_task_wdt_config_t cfg = { 10000, 0, true };          // surveillance 10 s
  esp_task_wdt_reconfigure(&cfg);
  esp_task_wdt_add(NULL);                                  // tache moteurs (loop)

  xTaskCreatePinnedToCore(tacheReseau, "reseau", 8192, NULL, 1, NULL, 0);   // tache reseau sur le coeur 0
  Serial.printf("[ROVER] tache reseau lancee sur le coeur 0 ; tache moteurs sur le coeur %d\n", xPortGetCoreID());
}

void loop() {
  esp_task_wdt_reset();                                    // la tache moteurs vit

  lireMoniteurSerie();

  // Un paquet toutes les 100 ms : la vitesse permise, ou l'arret.
  if (millis() - tDernierPaquet >= PERIODE_PAQUET_MS) {
    unsigned long ecart = millis() - tDernierPaquet;
    if (tDernierPaquet != 0 && ecart > 300) {              // normalement 100 ms entre deux paquets
      Serial.printf("[%lu ms] [TROU] %lu ms sans paquet envoye au Sabertooth\n", millis(), ecart);
    }
    tDernierPaquet = millis();
    int v = vitessePermise();
    envoyerVitesse(v);
    if (arretAAfficher) {                                  // le paquet d'arret est deja parti
      arretAAfficher = false;
      Serial.printf("[%lu ms] [ARRET] essai %d : dernier signe de vie a %lu ms, ordre d'arret a %lu ms, delai %lu ms (min %lu, max %lu)\n",
                    arretOrdre, nbArrets, arretSigne, arretOrdre, arretDelai, delaiMin, delaiMax);
      Serial.printf("[%lu ms] [LIEN] perdu : commande oubliee\n", arretOrdre);
      statutAPublier = true;
    }
    if (v != vitesseEnvoyee) {
      vitesseEnvoyee = v;
      afficherPaquets("vitesse envoyee au Sabertooth", v);
      statutAPublier = true;
    }
  }
  delay(1);
}
