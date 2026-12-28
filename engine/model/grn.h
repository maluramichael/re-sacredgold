#pragma once
// Granny-1.2b-Dateien (.GRN) aus models.pak: Container, Knotenbaum, Skelett, Netze, Materialien,
// Texturen, Durchgänge und Animationsspuren. Eigene Umsetzung ohne granny.dll.
//
// Formatwissen: OpenSacred docs/02-data-formats.md §4.2 (Container, Objekte, Skelett, Netze, Spuren),
// openheilig formats/granny-grn.md ("The material chain", "Per-bone animation record",
// "Which SUBMESH a draw batch paints"), Tag-Namen nach grn2glb über OpenSacred. Belegt an allen
// 4.993 Dateien beider Archive durch tests/test_model.cpp (CRC, Indizes, Zähler).
//
// Container (Offsets ab Dateianfang):
//   0x00 64 Byte Signatur (in allen Dateien gleich)
//   0x40 Wurzelkopf 32 Byte: u32 0xCA5E0000, u32 Anzahl Sektionen (3), u32 CRC-32 der Sektionstabelle,
//        u32 0, u32 Größe ab 0x40 bis Dateiende, 12 Nullbytes
//   0x60 Sektionstabelle 3 x 20 Byte {u32 Kennung, u32 0, u32 Offset, u32 CRC-32 der Sektion, u32 0};
//        eine Sektion reicht bis zur nächsten, die letzte bis Dateiende.
//   Sektion: u32 Anzahl Knoten, 12 Byte ohne Bedeutung, dann Knoten {u32 Kennung, u32 Offset ab
//        Sektionsbeginn, u32 Anzahl Nachfahren} in Vorordnung. Die Daten eines Knotens reichen bis zum
//        Offset des nächsten Knotens; der letzte Knoten ist der Abschluss 0xCA5EFFFF.
// Granny 1.2b kennt weder gepackte Sektionen noch Zeiger-Fixups oder einen Typbaum wie Granny 2:
// Verweise sind Nummern (ab 1) auf Knoten gleicher Art (belegt: CRC und Knotenbaum gehen in allen
// Dateien ohne Entpacken auf).
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "model/math3d.h"

namespace sacred {

// Kennungen der Knoten (untere 16 Bit, obere immer 0xCA5E).
enum GrnTag : uint32_t {
    kGrnStrings = 0xCA5E0200,
    kGrnTextureSection = 0xCA5E0304,
    kGrnTexture = 0xCA5E0301,
    kGrnTextureImages = 0xCA5E0305,
    kGrnTextureImage = 0xCA5E0303,
    kGrnSkeletonSection = 0xCA5E0507,
    kGrnSkeleton = 0xCA5E0505,
    kGrnBoneList = 0xCA5E0508,
    kGrnBone = 0xCA5E0506,
    kGrnMeshSection = 0xCA5E0602,
    kGrnMesh = 0xCA5E0601,
    kGrnVertexData = 0xCA5E0604,
    kGrnVertexSet = 0xCA5E0603,
    kGrnWeights = 0xCA5E0702,
    kGrnPositions = 0xCA5E0801,
    kGrnNormals = 0xCA5E0802,
    kGrnTexCoordSets = 0xCA5E0804,
    kGrnTexCoords = 0xCA5E0803,
    kGrnTriangles = 0xCA5E0901,
    kGrnChannelSection = 0xCA5E0B01,
    kGrnChannel = 0xCA5E0B00,
    kGrnFormSection = 0xCA5E0C01,
    kGrnForm = 0xCA5E0C00,
    kGrnFormBoneChannels = 0xCA5E0C02,
    kGrnFormMesh = 0xCA5E0C03,
    kGrnFormMeshes = 0xCA5E0C06,
    kGrnFormSkeletons = 0xCA5E0C07,
    kGrnFormSkeleton = 0xCA5E0C08,
    kGrnFormBoneBindings = 0xCA5E0C09,
    kGrnFormBoneBinding = 0xCA5E0C0A,
    kGrnMaterialSection = 0xCA5E0D01,
    kGrnMaterial = 0xCA5E0D00,
    kGrnMaterialColor = 0xCA5E0D02,
    kGrnMaterialTexture = 0xCA5E0D03,
    kGrnModelSection = 0xCA5E0E01,
    kGrnModel = 0xCA5E0E00,
    kGrnPass = 0xCA5E0E02,
    kGrnPassSources = 0xCA5E0E03,
    kGrnPassSourceSet = 0xCA5E0E04,
    kGrnPassSourceConst = 0xCA5E0E05,
    kGrnPassTriangles = 0xCA5E0E06,
    kGrnPassList = 0xCA5E0E07,
    kGrnObjectSection = 0xCA5E0F03,
    kGrnObject = 0xCA5E0F00,
    kGrnProperty = 0xCA5E0F01,
    kGrnValue = 0xCA5E0F02,
    kGrnReference = 0xCA5E0F04,
    kGrnProperties = 0xCA5E0F05,
    kGrnValues = 0xCA5E0F06,
    kGrnAnimationSection = 0xCA5E1205,
    kGrnAnimation = 0xCA5E1200,
    kGrnTrackList = 0xCA5E1203,
    kGrnTrack = 0xCA5E1204,
    kGrnEnd = 0xCA5EFFFF,
};

struct GrnBone {
    std::string name;      // __ObjectName des Kanals, den die Form dem Knochen gibt
    uint32_t parent = 0;   // Index ab 0; der Wurzelknochen 0 zeigt auf sich selbst
    uint32_t channel = 0;  // Transformationskanal ab 1 (Form 0C02)
    Vec3 translation;
    Quat rotation;
    Mat3 scale_shear;
};

// Eintrag der Form, der den lokalen Knochen k eines Netzes auf einen Skelettknochen abbildet.
struct GrnBoneBinding {
    uint32_t bone = 0;  // Skelettknochen ab 0
    float radius = 0;
    Vec3 min, max;  // Hülle der Positionen dieses Knochens im Knochenraum der Ruhelage
};

struct GrnWeight {
    uint32_t local_bone = 0;  // Index in GrnMesh::bones
    float weight = 0;
};

// Dreieck mit eigenen Indizes je Attribut (wie in 3ds Max): Positionen und Normalen.
struct GrnTriangle {
    uint32_t position[3] = {0, 0, 0};
    uint32_t normal[3] = {0, 0, 0};
};

struct GrnMesh {
    std::string name;
    std::vector<Vec3> positions;  // Modellraum der Ruhelage, Z oben
    std::vector<Vec3> normals;
    std::vector<std::vector<Vec3>> tex_coord_sets;  // je Satz u, v, w
    // Gewichte je Position: weights[weight_start[p] .. weight_start[p + 1]). Leer bei starren Netzen.
    std::vector<uint32_t> weight_start;
    std::vector<GrnWeight> weights;
    uint32_t max_influences = 0;
    std::vector<GrnTriangle> triangles;
    std::vector<GrnBoneBinding> bones;  // aus der Form (0C03 -> 0C09 -> 0C0A)
    bool rigid() const { return weights.empty(); }
};

enum GrnTextureFormat : uint32_t {
    kGrnTexRgbx = 0,        // roh, Zeilen von oben, R G B x
    kGrnTexRgba = 1,        // roh, R G B A
    kGrnTexVTexOpaque = 4,  // Bink-1-Bild (BIKi), nicht entpackt
    kGrnTexVTexAlpha = 5,
    kGrnTexExternal = 7,  // ohne Nutzlast, Bild kommt aus texture.pak
};

struct GrnTexture {
    std::string name;       // __ObjectName, Spiel sucht "<Name>.TGA" in texture.pak
    std::string file_name;  // __FileName (Pfad des Grafikers)
    uint32_t width = 0, height = 0, format = 0;
    std::vector<uint8_t> payload;  // nur bei den Rohformaten 0 und 1 übernommen
    uint32_t payload_size = 0;
};

struct GrnMaterial {
    int texture = -1;  // Index in GrnFile::textures oder -1
    bool has_color = false;
    float color[4] = {1, 1, 1, 1};
    std::string name;
};

// Quelle eines Durchgangs: Konstante (0E05) oder Satz der Texturkoordinaten des Netzes (0E04).
struct GrnPassSource {
    bool constant = true;
    Vec3 value{1, 1, 1};
    uint32_t set = 0;
};

struct GrnPassTriangle {
    uint32_t triangle = 0;                // Dreieck des Netzes
    uint32_t color_index[3] = {0, 0, 0};  // Eintrag im Satz der Farbquelle je Ecke (falls Satz)
    uint32_t uv_index[3] = {0, 0, 0};     // Eintrag im Satz der Texturquelle je Ecke (falls Satz)
};

// Ein Zeichendurchgang: Netz, Material und die Dreiecke, die er zeichnet (openheilig "Which SUBMESH a draw
// batch paints"; OpenSacred docs/02 §4.2 "the model -> 0E07 -> 0E02 passes").
struct GrnPass {
    uint32_t mesh = 0;  // Index in GrnFile::meshes (aufgelöst über die Formnetze)
    int material = -1;  // Index in GrnFile::materials
    GrnPassSource color, uv;
    std::vector<GrnPassTriangle> triangles;
};

// Kurve einer Spur: Interpolationsart, Zeiten (Sekunden, streng steigend ab 0), Werte mit stride Floats.
struct GrnCurve {
    uint32_t mode = 0;  // 0 Halten, 1 linear, 2 quadratischer B-Spline (Schlüssel sind Kontrollpunkte)
    uint32_t stride = 0;
    std::vector<float> times;
    std::vector<float> values;
    size_t keys() const { return times.size(); }
};

struct GrnTrack {
    uint32_t channel = 0;  // Transformationskanal ab 1
    std::string name;      // __ObjectName des Kanals
    int bone = -1;         // Knochen des eigenen Skeletts (über Form 0C02), -1 wenn keiner
    bool interleaved = false;
    GrnCurve translation, rotation, scale_shear;  // stride 3, 4, 9
};

struct GrnAnimation {
    std::vector<GrnTrack> tracks;
    float duration = 0;  // letzte Schlüsselzeit über alle Spuren (die Datei hat kein Längenfeld)
};

struct GrnObject {
    std::string name;       // __ObjectName
    std::string file_name;  // __FileName
};

struct GrnFile {
    // Container
    uint32_t section_count = 0;
    uint32_t node_count = 0;
    bool crc_ok = false;  // Sektionstabelle und alle Sektionen
    // Inhalt
    std::vector<std::string> strings;
    std::vector<GrnObject> objects;
    std::vector<uint32_t> channels;  // Kanal ab 1 -> Objekt ab 1
    std::vector<GrnBone> skeleton;
    std::vector<GrnMesh> meshes;
    std::vector<GrnTexture> textures;
    std::vector<GrnMaterial> materials;
    std::vector<GrnPass> passes;
    GrnAnimation animation;
};

// Liest eine ganze Granny-Datei. Wirft std::runtime_error mit Beschreibung der Stelle, wenn der Aufbau
// nicht passt (Index außerhalb, Knoten fehlt, Größe stimmt nicht).
GrnFile parse_grn(ByteView file);

// Heap memory behind a parsed file, for the budgets of the caches.
size_t memory_bytes(const GrnFile& g);

// CRC-32 (Polynom 0xEDB88320 wie zlib), eigene Umsetzung.
uint32_t crc32_ieee(ByteView data, uint32_t crc = 0);

}  // namespace sacred
