# Tulip Connect V2 S2 communicatie en besturingsinterface

**Functionele interfacespecificatie**  
Versie 1.0 · 16 november 2026  
Product: Tulip Connect V2, regelaar voor warmtepomp en thermisch buffervat

## Doel van dit document

Dit document beschrijft hoe de volledige Tulip S2-interface verbinding zal maken,
communiceren en de installatie zal aansturen. Het legt het beoogde productgedrag
vast voor technische beoordeling. Het is een ontwerpspecificatie en geen verklaring
van afgeronde validatie of certificering. Het woord ‘moet’ duidt een vereiste aan
voor de beoogde interface. Voorbeelden gebruiken fictieve eindpunten en bevatten
geen toegangsgegevens.

## 1. Systeemdoel en toepassingsgebied

De interface moet een externe energiemanager voor gebouwen in staat stellen het
energieverbruik van een door Tulip geregelde warmtepompinstallatie te coördineren.
De interface moet thermische flexibiliteit beschikbaar stellen, bedrijfsinformatie
uitwisselen en compatibele besturingsinstructies accepteren binnen de toegestane
grenzen van de installatie.

De externe energiemanager kan deze flexibiliteit gebruiken om verwarming af te
stemmen op andere verbruikers, zonne-energieproductie of een strategie op basis
van elektriciteitsprijzen. Deze optimalisatie behoort tot de externe energiemanager.
Tulip moet bepalen welk gedrag van de apparatuur op dat moment beschikbaar is en
geldige verzoeken vertalen naar het lokale regelsysteem.

De interface omvat een warmtepomp met een thermisch buffervat. Een cascade moet
als één resource worden weergegeven: de Tulip-master coördineert de slave-units
via de bestaande regelarchitectuur. Binnen dit profiel mag de CEM niet iedere
slave afzonderlijk aansturen via aparte S2-resources.

## 2. Rollen en protocolprofiel

| Onderdeel | Beoogd profiel |
| --- | --- |
| Energierol Tulip | Resource Manager (RM) |
| Energierol extern systeem | Customer Energy Manager (CEM) |
| Initiatief voor verbinding | Tulip, als HTTPS- en WebSocket-client |
| Communicatieserver | Klantspecifiek CEM-eindpunt |
| Netwerk | Ethernet, IPv4 en TCP/IP |
| Basis voor beveiligd transport | TLS 1.2 met certificaat- en hostnaamvalidatie |
| Basis voor sessieprotocol | S2 Connect 1.0.0; geselecteerde /v1-verbindings-API |
| Basis voor S2-berichten | S2 JSON v1.0.0 |
| Applicatiekanaal | Beveiligde WebSocket (WSS), tweerichtingsverkeer met JSON-berichten |
| Gekozen flexibiliteitsmodel | Fill Rate Based Control (FRBC), onder voorbehoud van definitieve modeluitwerking |
| Geen externe besturing | NOT_CONTROLABLE |

De energierol binnen S2 staat los van de TCP-client- of serverrol. Hoewel Tulip
de verbinding opent, kan de CEM instructies versturen via het tot stand gebrachte
kanaal. Het ontwerp vereist geen publiek toegankelijke inkomende besturingspoort
op de Tulip-regelaar. Ondersteuning voor PEBC, OMBC of andere optionele
S2-besturingsprofielen volgt niet automatisch uit dit ontwerp; ondersteunde
besturingstypen moeten expliciet worden bekendgemaakt.

## 3. Netwerkverbinding en eindpunten

Iedere installatie moet een geconfigureerd CEM-serviceadres hebben. Tulip mag niet
aannemen dat iedere klant dezelfde leverancier van energiemanagement gebruikt.
Een eindpunt kan zich in het lokale netwerk van de klant bevinden of op afstand
worden gehost, mits het vereiste verbindingsprofiel, de vertrouwensbasis en de
netwerkbereikbaarheid beschikbaar zijn.

Het installatienetwerk moet uitgaande TCP-communicatie naar de geselecteerde
CEM-hostnaam en poort toestaan. Ook moeten de geconfigureerde DNS- en bruikbare
tijdservices beschikbaar zijn. Nauwkeurige UTC-tijd is nodig voor certificaatcontroles
en berichten met tijdstempels. Het systeem mag certificaatvalidatie niet uitschakelen
wanneer de klok niet beschikbaar is.

`{apiBase}` is de geselecteerde basis-URL voor de verbindings-API, bijvoorbeeld
`https://cem.example.com:443/s2/v1`. Het padvoorvoegsel en de poort maken deel uit
van de installatie- of leveranciersconfiguratie. Dit zijn geen vaste Tulip-serviceadressen.

| Eindpunt of bewerking | Richting | Doel |
| --- | --- | --- |
| Geconfigureerde koppelservice | Inbedrijfstelling ↔ koppelservice | Geautoriseerde identiteiten en toegangsgegevens vastleggen; exacte service- en gebruikersinterface nog te selecteren |
| `POST {apiBase}/initiateSession` | Tulip → CEM-server | Authenticeren en een S2-sessie aanvragen |
| `POST {apiBase}/confirmAccessToken` | Tulip → CEM-server | Vernieuwd toegangstoken bevestigen en communicatiegegevens verkrijgen |
| Geretourneerde `websocketUrl` | Tulip → CEM-server, daarna beide richtingen | WSS tot stand brengen en S2 JSON-berichten uitwisselen |
| WebSocket Ping/Pong | Beide richtingen | Reactievermogen van de bestaande verbinding bewaken |

De WebSocket-URL moet uit het geauthenticeerde sessieantwoord worden overgenomen
en mag niet worden opgebouwd uit een vast verondersteld `/s2`-pad. Tulip moet WSS
vereisen en de geretourneerde bestemming toetsen aan het toegestane oorsprongsbeleid.
Het basisbeleid vereist dezelfde hostnaam en effectieve poort als de oorsprong van
de HTTPS-sessie. Een andere oorsprong vereist een expliciete ontwerp- en vertrouwenskeuze.

Lokale routering kan een expliciet ingestelde IPv4-override gebruiken. Deze override
mag alleen de routering wijzigen: TLS moet de geconfigureerde hostnaam blijven
valideren. Automatische ontdekking en mDNS/DNS-SD zijn optionele uitbreidingen voor
inbedrijfstelling en geen voorwaarden voor de hier beschreven configuratie met
expliciet eindpunt.

## 4. Inbedrijfstelling en configuratie

Tijdens de inbedrijfstelling moet de installatie aan één geautoriseerde CEM worden
gekoppeld en moet de gekozen toestemming voor externe besturing worden ingesteld.
Via een geauthenticeerd inbedrijfstellingsmechanisme moeten de volgende gegevens
worden aangeleverd:

| Gegeven | Vereiste betekenis |
| --- | --- |
| S2 ingeschakeld | Of Tulip de verbinding mag opzetten |
| CEM API-basis | HTTPS-servicehostnaam, optionele poort en geselecteerde API-basis |
| RM-identiteit | Vaste UUID die de Tulip-resource identificeert |
| CEM-identiteit | UUID die de geautoriseerde energiemanager identificeert |
| Vertrouwensmateriaal | Goedgekeurde CA- of certificaatvertrouwensinformatie voor het eindpunt |
| Koppelgegevens | Toegangsgegevens gebonden aan de geautoriseerde RM/CEM-koppeling |
| Optionele route | Expliciete lokale IPv4-route wanneer DNS-routering niet wordt gebruikt |
| Toestemming voor externe besturing | Of compatibele instructies de werking mogen beïnvloeden |
| Installatiemodel | Bufferparameters, sensoren, bedrijfsmogelijkheden en grenzen |

Het exacte installateursmenu, de configuratieregisters, de gebruikersinterface voor
koppeling en de service-integratie voor ontkoppeling blijven keuzes binnen de
productintegratie. Deze specificatie kent geen fictieve menunamen, registernummers
of HTTP-paden voor koppeling toe. Deze details moeten worden gepubliceerd in de
inbedrijfstellingshandleiding voor het vrijgegeven configuratiemechanisme.

De inbedrijfstelling moet netwerkbereikbaarheid, betrouwbare tijd, vertrouwen in
het eindpunt, identiteitsbinding en succesvolle sessieopbouw controleren. Externe
besturing moet niet beschikbaar zijn wanneer het thermische model ontbreekt,
de invoergegevens ongeldig zijn of toestemming is uitgeschakeld. Een wijziging
van de gekoppelde CEM moet geautoriseerde herconfiguratie vereisen; toegangsgegevens
van een andere koppeling mogen niet stilzwijgend worden hergebruikt.

## 5. Authenticatie en sessieopbouw

Zodra netwerk en tijd beschikbaar zijn, moet Tulip een TLS-verbinding met
certificaatvalidatie opzetten naar de geconfigureerde CEM. Sessieverzoeken moeten
worden geauthenticeerd met het aan de koppeling gebonden toegangstoken als
HTTPS Bearer-toegangsgegeven.

Een illustratief verzoek voor sessieopbouw is:

```http
POST /s2/v1/initiateSession HTTP/1.1
Host: cem.example.com
Authorization: Bearer <access-token>
Content-Type: application/json
```

```json
{
  "clientNodeId": "11111111-1111-4111-8111-111111111111",
  "serverNodeId": "22222222-2222-4222-8222-222222222222",
  "supportedS2MessageVersions": ["v1.0.0"],
  "supportedCommunicationProtocols": ["WebSocket"]
}
```

In dit HTTP-voorbeeld zijn automatisch gegenereerde lengte- en framingheaders
weggelaten. De exacte schema's van verzoeken en antwoorden worden bepaald door
de geselecteerde verbindings-API.

Het sessieproces moet de geselecteerde berichtversie en het transport valideren,
de herstelbare status van de tokenrotatie opslaan en het nieuwe toegangstoken
bevestigen. Na bevestiging moet Tulip de geretourneerde WebSocket-URL en het
kort geldige communicatietoken gebruiken om WSS op te zetten. De WebSocket
HTTP-upgrade moet het communicatietoken als Bearer-toegangsgegeven bevatten.

Toegangstokens en communicatietokens hebben verschillende doelen. Toegangstokens
moeten latere geauthenticeerde sessies ondersteunen; communicatietokens mogen
alleen worden gebruikt voor de sessieopbouw waarvoor ze zijn verstrekt. Bij
herverbinding moeten nieuwe communicatiegegevens worden verkregen. Een bestaand
kanaal mag niet worden gesloten alleen omdat het oorspronkelijke opbouwtoken
later verloopt.

Bij onderbroken tokenrotatie moet een herstelbare journaalstatus behouden blijven.
Ongeldige opslag of ingetrokken koppeling moet ongeautoriseerde communicatie
verhinderen. Geheimen mogen niet worden opgenomen in normale UART-uitvoer of
geëxporteerd bewijsmateriaal van de installatie.

## 6. Berichtuitwisseling in beide richtingen

Zodra WSS geopend is, moet iedere zijde zelfstandig berichten kunnen versturen.
Het kanaal moet UTF-8 JSON-tekst met de geselecteerde S2-berichtstructuur vervoeren.
TCP/TLS-leesgrenzen mogen niet als berichtgrenzen worden behandeld: gefragmenteerde
WebSocket-berichten moeten vóór verwerking door de applicatie worden samengevoegd
en gevalideerd.

De applicatievolgorde moet bestaan uit:

1. Handshake-informatie uitwisselen en compatibele protocolrollen en versie controleren.
2. Tulip-resourcegegevens, identiteit en beschikbare besturingstypen publiceren.
3. De keuze van het besturingstype door de CEM ontvangen en valideren.
4. Het toepasselijke resourcemodel, metingen en bedrijfsstatus publiceren.
5. Instructies voor het geselecteerde besturingstype ontvangen en valideren.
6. Ontvangst- of foutfeedback terugsturen en relevante bedrijfswijzigingen publiceren.

| Bericht of berichtgroep | Richting | Functie |
| --- | --- | --- |
| `Handshake`, `HandshakeResponse` | Volgens het overeengekomen sessieverloop | Compatibele applicatiecommunicatie opzetten |
| `ResourceManagerDetails` | Tulip → CEM | Resource-identiteit en bekendgemaakte mogelijkheden beschrijven |
| `SelectControlType` | CEM → Tulip | Een bekendgemaakt besturingstype selecteren |
| `PowerMeasurement` | Tulip → CEM | Beschikbare werkelijke elektrische vermogensmetingen rapporteren |
| FRBC-beschrijvings- en statusberichten | Tulip → CEM | Opslag, toegestaan vulgedrag en actuele status beschrijven |
| FRBC-instructies | CEM → Tulip | Toegestaan actuatorgedrag binnen het model aanvragen |
| `ReceptionStatus` | Ontvanger → afzender waar vereist | Acceptatie of afwijzing aan het oorspronkelijke bericht koppelen |

Berichtidentificaties moeten correlatie ondersteunen. ReceptionStatus moet naar
het betreffende bericht verwijzen en mag geen bevestigingslus veroorzaken.
Ongeldige inhoud, niet-ondersteunde selecties en instructies die strijdig zijn met
het actieve model moeten de toepasselijke protocolfoutafhandeling krijgen in
plaats van een actuator te activeren. Een ontvangstbevestiging mag niet als bewijs
van fysieke uitvoering worden beschouwd.

## 7. Besturingsmodel voor warmtepomp en buffer

FRBC moet de installatie voorstellen als thermische opslag met opties voor
warmteproductie. De CEM moet gedrag plannen op basis van de mogelijkheden die
Tulip publiceert; de CEM mag geen willekeurige schrijfopdrachten naar compressor,
klep of Modbus-registers sturen.

Het Tulip-model moet het bruikbare bufferbereik, de actuele geschatte opslagstatus,
toegestane productieopties, bedrijfsgrenzen en toepasselijke onzekerheid definiëren.
Buffergrootte, sensorplaatsing, bruikbare temperaturen en de omzetting van gemeten
omstandigheden naar de opslagrepresentatie moeten voor de installatie worden
gekalibreerd. Exacte numerieke parameters en FRBC-schemavelden moeten tijdens de
modelintegratie worden vastgelegd voordat besturing wordt vrijgegeven.

Tulip moet geldige FRBC-instructies vertalen naar verzoeken aan de bestaande
lokale regellaag. Deze laag moet bepalen welke warmtepompwerking en master/slave-
coördinatie toelaatbaar zijn. Elektrische vermogensgrenzen en thermische vulsnelheden
mogen niet als uitwisselbare grootheden worden behandeld zonder de vereiste
modelvertaling.

Voorbeeld van de beoogde werking:

1. Tulip rapporteert beschikbare thermische opslagcapaciteit en geldige productieopties.
2. De CEM vraagt een beschikbare optie aan om meer warmte op te slaan tijdens een gewenste energieperiode.
3. Tulip controleert de instructie, actuele bedrijfsomstandigheden en lokale grenzen.
4. De lokale regelaar voert het toelaatbare gedrag uit en Tulip rapporteert de status.
5. Wanneer de opslag zich vult of de beschikbaarheid verandert, werkt Tulip het model en de status bij zodat de CEM zijn verzoek kan aanpassen.

Dit voorbeeld beschrijft de beoogde interactie; het is geen voorspelling van
energiebesparing of verklaring dat een specifiek buffermodel al is gevalideerd.

## 8. Metingen en status

Bij publicatie van werkelijke metingen moeten de gemeten grootheid, eenheid,
tijdstempel en meetomvang worden aangegeven. Een waarde op installatieniveau
moet de opgegeven apparatuurgrens vertegenwoordigen, inclusief de relevante
cascade-units en hulpapparatuur waar gespecificeerd. Een meting van alleen de
master mag niet als verbruik van de volledige installatie worden aangeduid.

Waarden moeten worden afgeleid van beschikbare apparatuurmetingen of expliciet
als schatting worden aangeduid. Ontbrekende, verouderde of ongeldige invoer mag
niet worden vervangen door synthetische nulmetingen die als echte gegevens
worden gepresenteerd. Model- en statuswijzigingen die de flexibiliteit beïnvloeden
moeten worden gecommuniceerd zodat de CEM geen verouderde mogelijkheden blijft
gebruiken. Meetintervallen, wijzigingsdrempels en geldigheidsgrenzen voor gegevens
moeten in het vrijgegeven resourceprofiel worden vastgelegd; er wordt geen
universele bemonsteringsfrequentie verondersteld.

## 9. Lokale regie beveiligingen en terugvalgedrag

Apparatuurbeveiliging moet voorrang behouden op energieoptimalisatie. De lokale
adapter moet rekening houden met bedrijfsmodus, storingen, temperatuurgrenzen,
minimale compressortijden, ontdooien, vorstbeveiliging en de comfortgrenzen van
de installatie. S2 mag het bestaande beveiligde regelpad niet omzeilen.

De geautoriseerde gebruiker of installateur moet toestemming voor externe
besturing kunnen intrekken. Bij onbeschikbaarheid moet de interface de toepasselijke
niet-bestuurbare of onbeschikbare toestand communiceren. Instructies moeten worden
getoetst aan hun geldigheidsperiode en het actieve model en de actieve sessie.
Verlopen of verouderde instructies mogen niet als onbeperkte override blijven
bestaan of na herverbinding blind opnieuw worden uitgevoerd.

Bij communicatieverlies of het verlopen van een instructie moet Tulip terugvallen
op een vastgelegd lokaal regelbeleid dat past bij veilige autonome verwarming.
De exacte overgangstijden en het annuleringsgedrag moeten onderdeel zijn van de
acceptatiecriteria voor de besturingsintegratie. Een storingsmelding mag niet als
succesvolle uitvoering worden gepresenteerd.

## 10. Verbindingsbewaking herstel en samenloop met logging

Tulip moet WSS bewaken met Ping/Pong. Het lokale basisbeleid is een Ping 30 seconden
na openen of na de vorige overeenkomende Pong, met een reactietermijn van
15 seconden nadat de volledige Ping door TLS is geaccepteerd. Alleen een Pong
met de bijbehorende payload mag die controle voltooien. Inkomende CEM-Pings
moeten worden beantwoord. Dit zijn standaardwaarden van het Tulip-beleid en geen
universele S2-termijnen.

Bij verbindingsverlies moet de S2-eigenaar zijn resources vrijgeven en een nieuwe
sessie verkrijgen. Herhaalvertragingen moeten begrensd zijn om snelle opeenvolging
van verbindingspogingen te voorkomen. Configuratie-, vertrouwens-, koppelings- of
opslagfouten moeten zichtbaar worden voor corrigerende actie. De basiscoördinator
blokkeert na vijf opeenvolgende mislukte pogingen; een succesvol waargenomen open
kanaal zet dit aantal terug. Onbeperkt opnieuw proberen wordt niet voor iedere
foutcategorie toegezegd.

S2 en operationele logging moeten afzonderlijke verbindingen beheren. Een gedeelde
netwerkbeheerder moet stackopstart, link- en adresstatus en meldingen bij afsluiten
coördineren. Beide services blijven de netwerkhardware en het geheugenbudget
van de regelaar delen; gedrag bij gedeelde resources moet onderdeel zijn van de
systeemvalidatie.

## 11. Interoperabiliteit en installatieacceptatie

Een geschikte CEM moet de geconfigureerde communicatieserverrol, compatibele
S2-verbindings- en berichtversies, overeengekomen vertrouwens- en koppelgedrag en
ondersteuning voor het geselecteerde Tulip-resourceprofiel bieden. FRBC-ondersteuning
mag niet worden aangenomen alleen omdat een product algemene S2-ondersteuning
vermeldt. Deze specificatie verklaart geen compatibiliteit met een specifieke
commerciële CEM.

Installatieacceptatie moet geauthenticeerde sessieopbouw, berichten in beide
richtingen, de juiste resource-identiteit, geldige metingen, toegestane besturing
en afwijzing van ongeldige verzoeken aantonen. Ook moeten voorrang van lokale
beveiliging, verlopen van instructies, terugval bij communicatieverlies, herstel
na herstart en van toegangsgegevens en stabiele samenloop met logging worden
aangetoond. Bewijsmateriaal moet de gebruikte firmwarebuild, configuratie,
apparatuurmodellering en CEM identificeren. Dit document specificeert de beoogde
interface en acceptatieomvang; het vervangt dat buildspecifieke bewijs niet.

## 12. Referenties en configuratiebesluiten

Protocolreferenties:

- [Overzicht van S2-specificaties](https://docs.s2standard.org/docs/specs/).
- [S2 Connect 1.0.0](https://docs.s2standard.org/s2-connect/1.0.0/discovery-pairing-authentication/).
- [Officiële S2 JSON-berichtschema's](https://github.com/flexiblepower/s2-json).

De versiegrondslag, Tulip-clientrol en eindpuntbewerkingen hierboven volgen de
geselecteerde Tulip-architectuur. Definitieve CEM-selectie, integratie van
inbedrijfstelling en koppeling, het numerieke FRBC-model, de meetomvang,
bijwerkintervallen en gedetailleerde terugvalovergangen moeten vóór vrijgave
als beheerde interfacebesluiten worden vastgelegd. Een latere wijziging moet
worden verwerkt in deze specificatie en de bijbehorende interoperabiliteitstests;
zij mag niet worden afgeleid uit een ongedocumenteerde installatieaanname.
