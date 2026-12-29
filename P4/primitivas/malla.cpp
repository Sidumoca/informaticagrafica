#include "malla.hpp"
#include "../geometria/ray.hpp"

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

namespace {
PD comoPunto(const array<float, 3>& p) {
    return PD(p[0], p[1], p[2], 1.0f);
}

PD comoVector(const array<float, 3>& v) {
    return PD(v[0], v[1], v[2], 0.0f);
}

array<float, 3> componentes(const PD& v) {
    return {v[0], v[1], v[2]};
}

PD normalizada(const PD& n, const PD& alternativa) {
    const float modulo = n.module();
    if (modulo > 1e-8f) return n / modulo;
    const float moduloAlternativa = alternativa.module();
    if (moduloAlternativa > 1e-8f) return alternativa / moduloAlternativa;
    return PD(0.0f, 1.0f, 0.0f, 0.0f);
}

PD rotar(const PD& vector, const PD& grados) {
    constexpr float gradosARadianes = static_cast<float>(M_PI) / 180.0f;
    const float x = grados[0] * gradosARadianes;
    const float y = grados[1] * gradosARadianes;
    const float z = grados[2] * gradosARadianes;

    const float y1 = cos(x) * vector[1] - sin(x) * vector[2];
    const float z1 = sin(x) * vector[1] + cos(x) * vector[2];
    const float x2 = cos(y) * vector[0] + sin(y) * z1;
    const float z2 = -sin(y) * vector[0] + cos(y) * z1;
    return PD(cos(z) * x2 - sin(z) * y1,
              sin(z) * x2 + cos(z) * y1,
              z2, 0.0f);
}

class DispositivoEmbree {
public:
    DispositivoEmbree() : dispositivo(rtcNewDevice(nullptr)) {
        if (dispositivo == nullptr) {
            const RTCError error = rtcGetDeviceError(nullptr);
            throw runtime_error(string("No se pudo crear el dispositivo Embree: ") +
                                rtcGetErrorString(error));
        }
    }

    ~DispositivoEmbree() {
        if (dispositivo != nullptr) rtcReleaseDevice(dispositivo);
    }

    RTCDevice dispositivo;
};

RTCDevice obtenerDispositivoEmbree() {
    static DispositivoEmbree compartido;
    return compartido.dispositivo;
}

bool comprobarErrorEmbree(RTCDevice dispositivo, const char* operacion,
                          bool resultadoValido = true) {
    const RTCError error = rtcGetDeviceError(dispositivo);
    if (error == RTC_ERROR_NONE && resultadoValido) return false;
    cerr << "Error de Embree al " << operacion << ": "
         << (error == RTC_ERROR_NONE ? "resultado invalido" : rtcGetErrorString(error))
         << endl;
    return true;
}
}

Malla::Malla(const string& rutaModelo, PD escala, PD posicion, PD rotacion, bool suavizado,
             Emision emisionIn, Reflectancia reflectanciaIn,
             CoeficientesMedio coeficientesMedioIn, float indiceRefraccionIn)
    : Primitiva(emisionIn, reflectanciaIn, coeficientesMedioIn, indiceRefraccionIn),
      suavizado(suavizado) {
    if (!posicion.isPoint() || std::fabs(escala[0]) <= 1e-8f ||
        std::fabs(escala[1]) <= 1e-8f || std::fabs(escala[2]) <= 1e-8f) {
        cerr << "La posicion y escala de la malla deben ser validas." << endl;
        return;
    }

    cargarModelo(rutaModelo, escala, posicion, rotacion);
    if (!vertices.empty() && !caras.empty() && construirEscena()) return;
    vertices.clear();
    caras.clear();
    normales.clear();
}

Malla::~Malla() {
    if (escenaEmbree != nullptr) rtcReleaseScene(escenaEmbree);
    if (dispositivoEmbree != nullptr) rtcReleaseDevice(dispositivoEmbree);
}

void Malla::cargarModelo(const string& rutaModelo, PD escala, PD posicion, PD rotacion) {
    Assimp::Importer importer;
    const aiScene* escena = importer.ReadFile(
        rutaModelo, aiProcess_Triangulate | aiProcess_PreTransformVertices);
    if (escena == nullptr || escena->mRootNode == nullptr ||
        (escena->mFlags & AI_SCENE_FLAGS_INCOMPLETE) != 0) {
        cerr << "No se puede cargar la malla " << rutaModelo << ": "
             << importer.GetErrorString() << endl;
        return;
    }

    size_t verticesTotales = 0;
    size_t carasTotales = 0;
    for (unsigned int i = 0; i < escena->mNumMeshes; ++i) {
        const aiMesh* malla = escena->mMeshes[i];
        if (malla == nullptr || malla->mVertices == nullptr || malla->mNumVertices == 0)
            continue;
        if (malla->mNumVertices > numeric_limits<size_t>::max() - verticesTotales ||
            malla->mNumFaces > numeric_limits<size_t>::max() - carasTotales) {
            cerr << "La malla excede el espacio de indices disponible: " << rutaModelo << endl;
            return;
        }
        verticesTotales += malla->mNumVertices;
        carasTotales += malla->mNumFaces;
    }
    if (verticesTotales > static_cast<uint64_t>(numeric_limits<uint32_t>::max()) + 1) {
        cerr << "La malla tiene demasiados vertices para indices Embree de 32 bits: "
             << rutaModelo << endl;
        return;
    }

    vertices.reserve(verticesTotales);
    caras.reserve(carasTotales);
    const size_t maxIndice = numeric_limits<uint32_t>::max();
    vector<uint8_t> normalesImportadas;
    if (suavizado) {
        normales.reserve(verticesTotales);
        normalesImportadas.reserve(verticesTotales);
    }

    for (unsigned int indiceMalla = 0; indiceMalla < escena->mNumMeshes; ++indiceMalla) {
        const aiMesh* malla = escena->mMeshes[indiceMalla];
        if (malla == nullptr || malla->mVertices == nullptr || malla->mNumVertices == 0)
            continue;

        const size_t baseVertice = vertices.size();
        for (unsigned int i = 0; i < malla->mNumVertices; ++i) {
            const aiVector3D& v = malla->mVertices[i];
            const PD verticeEscalado(v.x * escala[0], v.y * escala[1], v.z * escala[2], 0.0f);
            const PD vertice = rotar(verticeEscalado, rotacion);
            vertices.push_back({posicion[0] + vertice[0],
                                posicion[1] + vertice[1],
                                posicion[2] + vertice[2]});

            if (suavizado && malla->HasNormals()) {
                const aiVector3D& n = malla->mNormals[i];
                const PD normalEscalada(n.x / escala[0], n.y / escala[1], n.z / escala[2], 0.0f);
                normales.push_back(componentes(
                    normalizada(rotar(normalEscalada, rotacion), PD(0, 1, 0, 0))));
                normalesImportadas.push_back(1);
            } else if (suavizado) {
                normales.push_back({0.0f, 0.0f, 0.0f});
                normalesImportadas.push_back(0);
            }
        }

        if (malla->mFaces == nullptr) continue;
        for (unsigned int i = 0; i < malla->mNumFaces; ++i) {
            const aiFace& cara = malla->mFaces[i];
            if (cara.mIndices == nullptr || cara.mNumIndices < 3) continue;

            bool indicesValidos = true;
            for (unsigned int j = 0; j < cara.mNumIndices; ++j) {
                if (cara.mIndices[j] >= malla->mNumVertices) {
                    indicesValidos = false;
                    break;
                }
            }
            if (!indicesValidos) {
                cerr << "Cara con indice de vertice invalido en " << rutaModelo << endl;
                continue;
            }

            for (unsigned int j = 1; j + 1 < cara.mNumIndices; ++j) {
                const size_t i0 = baseVertice + cara.mIndices[0];
                const size_t i1 = baseVertice + cara.mIndices[j];
                const size_t i2 = baseVertice + cara.mIndices[j + 1];
                if (i0 > maxIndice || i1 > maxIndice || i2 > maxIndice) {
                    cerr << "Cara fuera del rango de indices Embree en " << rutaModelo << endl;
                    continue;
                }
                caras.push_back({static_cast<uint32_t>(i0),
                                 static_cast<uint32_t>(i1),
                                 static_cast<uint32_t>(i2)});
            }
        }
    }

    if (vertices.empty() || caras.empty()) {
        cerr << "La malla no contiene vertices o caras: " << rutaModelo << endl;
        return;
    }

    size_t carasValidas = 0;
    for (size_t i = 0; i < caras.size(); ++i) {
        const auto cara = caras[i];
        const PD p0 = comoPunto(vertices[cara[0]]);
        const PD p1 = comoPunto(vertices[cara[1]]);
        const PD p2 = comoPunto(vertices[cara[2]]);
        const PD normalCara = (p1 - p0).cross(p2 - p0);
        if (normalCara.module() <= 1e-8f) continue;

        caras[carasValidas++] = cara;
        if (suavizado) {
            for (const uint32_t indice : cara) {
                if (normalesImportadas[indice] != 0) continue;
                for (int eje = 0; eje < 3; ++eje)
                    normales[indice][eje] += normalCara[eje];
            }
        }
    }
    caras.resize(carasValidas);
    if (caras.empty()) {
        cerr << "La malla no contiene triangulos validos: " << rutaModelo << endl;
        return;
    }

    if (suavizado) {
        const PD normalAlternativa(0, 1, 0, 0);
        for (size_t i = 0; i < normales.size(); ++i) {
            if (normalesImportadas[i] == 0)
                normales[i] = componentes(normalizada(comoVector(normales[i]), normalAlternativa));
        }
    }

    cout << "Malla cargada: " << caras.size() << " triangulos desde " << rutaModelo << endl;
}

bool Malla::construirEscena() {
    if (caras.size() > static_cast<uint64_t>(numeric_limits<uint32_t>::max()) + 1) {
        cerr << "La malla tiene demasiadas caras para Embree." << endl;
        return false;
    }

    dispositivoEmbree = obtenerDispositivoEmbree();
    rtcRetainDevice(dispositivoEmbree);

    RTCScene escena = rtcNewScene(dispositivoEmbree);
    if (comprobarErrorEmbree(dispositivoEmbree, "crear la escena", escena != nullptr)) {
        if (escena != nullptr) rtcReleaseScene(escena);
        return false;
    }

    rtcSetSceneFlags(escena, RTC_SCENE_FLAG_COMPACT);
    if (comprobarErrorEmbree(dispositivoEmbree, "configurar la escena compacta")) {
        rtcReleaseScene(escena);
        return false;
    }

    RTCGeometry geometria = rtcNewGeometry(dispositivoEmbree, RTC_GEOMETRY_TYPE_TRIANGLE);
    if (comprobarErrorEmbree(dispositivoEmbree, "crear la geometria", geometria != nullptr)) {
        if (geometria != nullptr) rtcReleaseGeometry(geometria);
        rtcReleaseScene(escena);
        return false;
    }

    rtcSetSharedGeometryBuffer(geometria, RTC_BUFFER_TYPE_VERTEX, 0, RTC_FORMAT_FLOAT3,
                               vertices.data(), 0, sizeof(vertices[0]), vertices.size());
    if (comprobarErrorEmbree(dispositivoEmbree, "compartir el buffer de vertices")) {
        rtcReleaseGeometry(geometria);
        rtcReleaseScene(escena);
        return false;
    }

    rtcSetSharedGeometryBuffer(geometria, RTC_BUFFER_TYPE_INDEX, 0, RTC_FORMAT_UINT3,
                               caras.data(), 0, sizeof(caras[0]), caras.size());
    if (comprobarErrorEmbree(dispositivoEmbree, "compartir el buffer de caras")) {
        rtcReleaseGeometry(geometria);
        rtcReleaseScene(escena);
        return false;
    }

    rtcCommitGeometry(geometria);
    if (comprobarErrorEmbree(dispositivoEmbree, "confirmar la geometria")) {
        rtcReleaseGeometry(geometria);
        rtcReleaseScene(escena);
        return false;
    }

    const unsigned int idGeometria = rtcAttachGeometry(escena, geometria);
    rtcReleaseGeometry(geometria);
    if (comprobarErrorEmbree(dispositivoEmbree, "adjuntar la geometria",
                             idGeometria != RTC_INVALID_GEOMETRY_ID)) {
        rtcReleaseScene(escena);
        return false;
    }

    rtcCommitScene(escena);
    if (comprobarErrorEmbree(dispositivoEmbree, "construir la aceleracion de la escena")) {
        rtcReleaseScene(escena);
        return false;
    }

    escenaEmbree = escena;
    return true;
}

bool Malla::intersecta(const Ray& ray, PD& puntoInterseccionOut, PD& normalOut) const {
    if (caras.empty() || escenaEmbree == nullptr) return false;

    RTCRayHit rayoImpacto{};
    rayoImpacto.ray.org_x = ray.origen[0];
    rayoImpacto.ray.org_y = ray.origen[1];
    rayoImpacto.ray.org_z = ray.origen[2];
    rayoImpacto.ray.dir_x = ray.direccion[0];
    rayoImpacto.ray.dir_y = ray.direccion[1];
    rayoImpacto.ray.dir_z = ray.direccion[2];
    rayoImpacto.ray.tnear = 0.0f;
    rayoImpacto.ray.tfar = numeric_limits<float>::infinity();
    rayoImpacto.ray.time = 0.0f;
    rayoImpacto.ray.mask = 0xFFFFFFFF;
    rayoImpacto.ray.id = 0;
    rayoImpacto.ray.flags = 0;
    rayoImpacto.hit.geomID = RTC_INVALID_GEOMETRY_ID;
    rayoImpacto.hit.primID = RTC_INVALID_GEOMETRY_ID;
    for (unsigned int& idInstancia : rayoImpacto.hit.instID)
        idInstancia = RTC_INVALID_GEOMETRY_ID;

    RTCIntersectArguments argumentos;
    rtcInitIntersectArguments(&argumentos);
    rtcIntersect1(escenaEmbree, &rayoImpacto, &argumentos);
    if (rayoImpacto.hit.geomID == RTC_INVALID_GEOMETRY_ID) return false;
    if (rayoImpacto.hit.primID >= caras.size()) {
        cerr << "Embree devolvio un indice de triangulo invalido." << endl;
        return false;
    }

    const PD punto = ray.origen + ray.direccion * rayoImpacto.ray.tfar;
    puntoInterseccionOut = punto;
    const PD normalCara = normalizada(
        PD(rayoImpacto.hit.Ng_x, rayoImpacto.hit.Ng_y, rayoImpacto.hit.Ng_z, 0.0f),
        PD(0.0f, 1.0f, 0.0f, 0.0f));
    normalOut = normalCara;

    if (suavizado) {
        const auto& cara = caras[rayoImpacto.hit.primID];
        const float u = rayoImpacto.hit.u;
        const float v = rayoImpacto.hit.v;
        const PD normalSuave =
            (1.0f - u - v) * comoVector(normales[cara[0]]) +
            u * comoVector(normales[cara[1]]) +
            v * comoVector(normales[cara[2]]);
        const PD normalSuaveNormalizada = normalizada(normalSuave, normalCara);
        // Evita invertir la orientación de la cara al interpolar normales.
        if (normalSuaveNormalizada.dot(ray.direccion) * normalCara.dot(ray.direccion) > 0.0f)
            normalOut = normalSuaveNormalizada;
    }

    return true;
}
