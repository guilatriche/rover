// Test 21 : duree d'une tentative de reconnexion MQTT, et trous dans l'envoi des paquets.
// Programme complet. Base : test_20 (meme montage, memes sujets MQTT, meme page, meme commande 14).
//
// Constat du 7 decembre au soir (T13, retroaction RT8), avec test_20 :
//   - Mosquitto arrete (docker stop) : tentatives toutes les 2 s, echec immediat (code -2).
//   - Reseau de la VM coupe : tentatives toutes les 3 s au lieu de 2 s, ce qui laisse penser
//     que chaque tentative bloque le programme environ 3 s (deduit, non mesure).
//
// Changements par rapport au test 20 (rien d'autre ne change) :
//   1. [MQTT] : duree de chaque tentative de connexion, mesuree avec millis() avant et apres
//      mqtt.connect(), affichee en ms.
//   2. [TROU] : si plus de 300 ms se sont ecoulees depuis le paquet precedent (normalement 100 ms),
//      le programme affiche la duree sans paquet. Le Sabertooth arrete les moteurs apres 1 s
//      sans paquet (commande 14).
//
// Essai (roues en l'air, latch 20 %) : variante B, reseau de la VM coupe environ 30 s
//   (VirtualBox : Peripheriques > Reseau > Connecter la carte reseau), puis remis.
//
// ----- Reprise de l'en-tete du test 20 -----
// Test 20 (repris) : arret quand le programme est fige, par le delai de securite serie du Sabertooth.
// Programme complet. Base : test_19 (meme montage, memes sujets MQTT, meme page).
//
// Constat du test 19 (T26, 7 decembre) : programme fige volontairement ("bloquer"),
//   les roues continuent de tourner environ 10 s, jusqu'au redemarrage par la minuterie
//   de surveillance, car le Sabertooth garde la derniere vitesse recue.
//
// Essai de correction : au demarrage, le programme envoie au Sabertooth la commande 14
//   (delai de securite serie) avec la valeur 10, soit 10 x 100 ms = 1 s : si aucun paquet
//   n'arrive pendant 1 s, le Sabertooth arrete les moteurs. En marche normale, un paquet part
//   toutes les 100 ms, donc ce delai n'intervient pas.
//   A VERIFIER : la notice du Sabertooth 2x5 doit confirmer cette commande. S'il ne la connait pas,
//   il l'ignore : les roues tournent alors encore environ 10 s apres "bloquer".
//
// Ce que l'essai doit montrer (roues en l'air) :
//   1. "bloquer" pendant que les roues tournent : arret en environ 1 s au lieu de 10 s.
//   2. Fil de S1 retire pendant que les roues tournent : arret en environ 1 s
//      (le 7 novembre, essai 11, les roues continuaient d'avancer).
//
// Autre changement : la ligne [ARRET] est ecrite apres l'envoi du paquet d'arret
//   (au test 19, l'ecriture retardait le paquet de 12 a 13 ms).
//
// Reprise du test 19 :
// Programme complet. Base : test_17 (meme montage, memes sujets MQTT, meme page).
//
// But : mesurer le delai entre le dernier signe de vie recu et l'ordre d'arret,
//   et le comparer a 1,2 s (exigences 2 et 13 du dossier).
//   Deux methodes :
//   - Moniteur serie (methode de secours, risque R2) : a chaque perte de liaison,
//     le programme affiche l'heure (ms) du dernier signe de vie, l'heure de l'ordre
//     d'arret et le delai, avec le minimum et le maximum depuis le demarrage.
//   - Oscilloscope : voie 1 sur GPIO 23 (change d'etat a chaque signe de vie recu),
//     voie 2 sur GPIO 13 (passe a 3,3 V quand l'ordre d'arret part pour perte de liaison).
//     Masse des sondes sur le GND de la LilyGO, jamais sur une borne des moteurs.
//
// Changements par rapport au test 17 :
//   - Delai de perte de liaison : 1 s (exigence 2), au lieu de 2 s.
//   - GPIO 23 et GPIO 13 : signaux de test pour l'oscilloscope.
//   - Heures en ms et delais affiches dans le moniteur serie ([ARRET]).
//   - Blocage volontaire : taper "bloquer" puis Entree dans le moniteur serie (pour T26).
//     Le programme se fige, la minuterie de surveillance (10 s) redemarre l'ESP32,
//     GPIO 19 redevient libre et S2 arrete les roues.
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
// Deroulement de l'essai (dossier, section 22.1) :
//   1. Page de pilotage ouverte, mode "latch", 25 %, "Envoyer les signes de vie" active.
//   2. Couper la liaison : 5 fois en fermant la page, 5 fois en coupant le Wi-Fi.
//   3. Noter le delai affiche ; verifier que les roues restent a l'arret pendant 10 s
//      apres la reouverture de la page sans commande.
//
// Regles reprises du test 17 :
//   - Mode "hold" : commande renvoyee au moins toutes les 0,5 s, sinon arret.
//   - Mode "latch" : la vitesse est gardee tant que des signes de vie (cmd/hb) ou des commandes arrivent.
//     Sans rien pendant 1 s : arret ET commande oubliee (il faut un nouvel ordre).
//   - Aucune commande n'est appliquee si le broker MQTT n'est pas connecte.
//   - Vitesse limitee : 100 % de la page = DATA_MAX (40 sur 127).
//   - Au demarrage : ordres d'arret envoyes pendant 1 s avant de relacher S2.
//   - Le 170 est renvoye avec chaque paquet.
//   - Minuterie de surveillance de 10 s.
//   - La perte de liaison est verifiee a chaque paquet (toutes les 100 ms) : delai attendu
//     entre 1,0 et 1,1 s environ.
//
// Format d'un paquet : adresse, commande, donnee, somme de controle = (adresse + commande + donnee) & 127.
//
// Sujets MQTT (racine : rover/rover-01) :
//   cmd/drive  JSON {"mode":"hold"|"latch","speed":0..100}
//   cmd/hb     signe de vie (texte quelconque), envoye toutes les 0,3 s par la page
//   status     JSON publie toutes les 2 s et a chaque changement de vitesse
//   online     "true" / "false" (testament)
//
// secrets.h : copier a cote de ce fichier celui du test 17 (il n'est jamais publie).

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <esp_task_wdt.h>
#include "secrets.h"

const char *VERSION_PROGRAMME = "2026-12-07-test21";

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
PubSubClient mqtt(reseau);

char topicDrive[64], topicHb[64], topicStatus[64], topicOnline[64];

int vitesseVoulue = 0;                        // 0..100, demandee par la page
bool modeMaintenu = true;                     // true = hold, false = latch
int vitesseEnvoyee = -1;                      // derniere vitesse envoyee au Sabertooth
bool lienVivant = false;
unsigned long tDerniereCommande = 0;
unsigned long tDernierSigne = 0;
unsigned long tDernierPaquet = 0;
unsigned long tStatut = 0;
unsigned long tTentativeMqtt = 0;

bool etatSigne = false;                       // etat de GPIO 23
int nbArrets = 0;                             // pertes de liaison depuis le demarrage
unsigned long delaiMin = 0, delaiMax = 0;     // delais mesures (ms)
String ligneSerie = "";                       // pour la commande "bloquer"
bool arretAAfficher = false;                  // la ligne [ARRET] est ecrite apres l'envoi du paquet
unsigned long arretSigne = 0, arretOrdre = 0, arretDelai = 0;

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
  tDernierSigne = maintenant;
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
  bool nouvelle = (vitesse != vitesseVoulue) || (modeMaintenu != (strcmp(mode, "hold") == 0));
  vitesseVoulue = vitesse;
  modeMaintenu = (strcmp(mode, "hold") == 0);
  tDerniereCommande = maintenant;
  signeDeVie(maintenant);                     // une commande prouve aussi que le lien est vivant

  if (!modeMaintenu || nouvelle) {
    Serial.printf("[%lu ms] [CMD] recue : mode %s, vitesse %d %%\n", maintenant, mode, vitesse);
    afficherPaquets("commande", vitesse);
  }
}

void connecterMqtt() {
  if (WiFi.status() != WL_CONNECTED || mqtt.connected()) return;
  unsigned long maintenant = millis();
  if (tTentativeMqtt != 0 && maintenant - tTentativeMqtt < 2000) return;
  tTentativeMqtt = maintenant;

  Serial.printf("[%lu ms] [MQTT] connexion... ", maintenant);
  bool ok = mqtt.connect("rover-01-moteurs", MQTT_USER, MQTT_PASS, topicOnline, 0, true, "false");
  unsigned long duree = millis() - maintenant;          // duree de la tentative (le programme attend pendant ce temps)
  if (ok) {
    Serial.printf("OK, tentative de %lu ms\n", duree);
    mqtt.publish(topicOnline, "true", true);
    mqtt.subscribe(topicDrive);
    mqtt.subscribe(topicHb);
    vitesseVoulue = 0;                        // apres une (re)connexion, rien ne repart seul
  } else {
    Serial.printf("echec, code %d, tentative de %lu ms\n", mqtt.state(), duree);   // 4 = mauvais identifiants, 5 = non autorise, -2 = injoignable
  }
}

// Vitesse reellement permise : zero sans broker, sans commande recente (hold) ou sans signe de vie (latch).
// La perte de liaison est evaluee avant le test du broker, pour que chaque arret soit mesure
// meme si la connexion MQTT tombe en meme temps (coupure du Wi-Fi).
int vitessePermise() {
  unsigned long maintenant = millis();

  bool lien = (maintenant - tDernierSigne <= DELAI_LIEN_MS);
  if (lien != lienVivant) {
    lienVivant = lien;
    if (!lien) {
      digitalWrite(PIN_ARRET, HIGH);          // oscilloscope voie 2 : l'ordre d'arret part maintenant
      unsigned long delai = maintenant - tDernierSigne;
      nbArrets++;
      if (nbArrets == 1 || delai < delaiMin) delaiMin = delai;
      if (nbArrets == 1 || delai > delaiMax) delaiMax = delai;
      arretAAfficher = true;                  // affiche apres l'envoi du paquet d'arret (voir loop)
      arretSigne = tDernierSigne; arretOrdre = maintenant; arretDelai = delai;
      vitesseVoulue = 0;                      // la commande est oubliee : il faut un nouvel ordre
    } else {
      digitalWrite(PIN_ARRET, LOW);           // pret pour l'essai suivant
      Serial.printf("[%lu ms] [LIEN] ok\n", maintenant);
      publierStatut();
    }
  }
  if (!mqtt.connected()) { vitesseVoulue = 0; return 0; }
  if (!lien) return 0;
  if (modeMaintenu && (maintenant - tDerniereCommande > DELAI_HOLD_MS)) return 0;
  return vitesseVoulue;
}

// Commande "bloquer" dans le moniteur serie : le programme se fige (pour T26).
void lireMoniteurSerie() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      ligneSerie.trim();
      if (ligneSerie == "bloquer") {
        Serial.printf("[%lu ms] [BLOCAGE] programme fige volontairement ; redemarrage attendu par la minuterie de surveillance (10 s)\n", millis());
        Serial.flush();
        while (true) { }                      // plus de esp_task_wdt_reset() : la minuterie redemarre l'ESP32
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
  Serial.println("\n[ROVER] test 21 : duree des tentatives de reconnexion MQTT et trous sans paquet");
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
  Serial.printf("[ROVER] commande 14 envoyee au Sabertooth : delai de securite serie %d x 100 ms (a verifier sur le 2x5)\n", DELAI_SERIE);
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
  esp_task_wdt_add(NULL);
}

void loop() {
  esp_task_wdt_reset();                                    // le programme vit

  lireMoniteurSerie();

  static bool wifiAvant = false;
  bool wifiMaintenant = (WiFi.status() == WL_CONNECTED);
  if (wifiMaintenant != wifiAvant) {
    wifiAvant = wifiMaintenant;
    if (wifiMaintenant) Serial.printf("[%lu ms] [WIFI] connecte, adresse %s, rssi %d\n", millis(), WiFi.localIP().toString().c_str(), WiFi.RSSI());
    else Serial.printf("[%lu ms] [WIFI] deconnecte\n", millis());
  }

  connecterMqtt();
  mqtt.loop();

  // Un paquet toutes les 100 ms : la vitesse permise, ou l'arret.
  if (millis() - tDernierPaquet >= PERIODE_PAQUET_MS) {
    unsigned long ecart = millis() - tDernierPaquet;
    if (tDernierPaquet != 0 && ecart > 300) {                // normalement 100 ms entre deux paquets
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
      publierStatut();
    }
    if (v != vitesseEnvoyee) {
      vitesseEnvoyee = v;
      afficherPaquets("vitesse envoyee au Sabertooth", v);
      publierStatut();
    }
  }

  if (millis() - tStatut >= PERIODE_STATUT_MS) {
    tStatut = millis();
    publierStatut();
  }
}
