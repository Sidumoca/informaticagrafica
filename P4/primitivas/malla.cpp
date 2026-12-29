#include "malla.hpp"

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <numeric>
#include <string>
#include <utility>
#include <vector>

using namespace std;

bool Malla::usarBVH = true;

namespace {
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
    if (!triangulos.empty()) construirEscena();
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

    vector<PD> vertices;
    vector<PD> normales;
    vector<array<size_t, 3>> caras;

    for (unsigned int indiceMalla = 0; indiceMalla < escena->mNumMeshes; ++indiceMalla) {
        const aiMesh* malla = escena->mMeshes[indiceMalla];
        if (malla == nullptr || malla->mVertices == nullptr || malla->mNumVertices == 0)
            continue;

        const size_t baseVertice = vertices.size();
        for (unsigned int i = 0; i < malla->mNumVertices; ++i) {
            const aiVector3D& v = malla->mVertices[i];
            const PD verticeEscalado(v.x * escala[0], v.y * escala[1], v.z * escala[2], 0.0f);
            const PD vertice = rotar(verticeEscalado, rotacion);
            vertices.emplace_back(posicion[0] + vertice[0],
                                  posicion[1] + vertice[1],
                                  posicion[2] + vertice[2], 1.0f);

            if (malla->HasNormals()) {
                const aiVector3D& n = malla->mNormals[i];
                const PD normalEscalada(n.x / escala[0], n.y / escala[1], n.z / escala[2], 0.0f);
                normales.push_back(normalizada(rotar(normalEscalada, rotacion), PD(0, 1, 0, 0)));
            } else {
                normales.emplace_back(0, 0, 0, 0);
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
                caras.push_back({baseVertice + cara.mIndices[0],
                                 baseVertice + cara.mIndices[j],
                                 baseVertice + cara.mIndices[j + 1]});
            }
        }
    }

    if (vertices.empty() || caras.empty()) {
        cerr << "La malla no contiene vertices o caras: " << rutaModelo << endl;
        return;
    }

    vector<PD> normalesVertices(vertices.size(), PD(0, 0, 0, 0));
    for (const auto& cara : caras) {
        const size_t i0 = cara[0], i1 = cara[1], i2 = cara[2];
        PD n = (vertices[i1] - vertices[i0]).cross(vertices[i2] - vertices[i0]);
        if (n.module() <= 1e-8f) continue;
        normalesVertices[i0] = normalesVertices[i0] + n;
        normalesVertices[i1] = normalesVertices[i1] + n;
        normalesVertices[i2] = normalesVertices[i2] + n;
    }
    for (PD& n : normalesVertices) n = normalizada(n, PD(0, 1, 0, 0));

    for (const auto& cara : caras) {
        const size_t i0 = cara[0], i1 = cara[1], i2 = cara[2];
        const PD& p1 = vertices[i0];
        const PD& p2 = vertices[i1];
        const PD& p3 = vertices[i2];
        PD normalCara = (p2 - p1).cross(p3 - p1);
        if (normalCara.module() <= 1e-8f) continue;
        normalCara = normalizada(normalCara, PD(0, 1, 0, 0));

        Triangulo triangulo(p1, p2, p3, emision, reflectancia, coeficientesMedio, indiceRefraccion);
        const PD& n0 = normales[i0].module() > 1e-8f ? normales[i0] :
                       (suavizado ? normalesVertices[i0] : normalCara);
        const PD& n1 = normales[i1].module() > 1e-8f ? normales[i1] :
                       (suavizado ? normalesVertices[i1] : normalCara);
        const PD& n2 = normales[i2].module() > 1e-8f ? normales[i2] :
                       (suavizado ? normalesVertices[i2] : normalCara);
        triangulos.push_back(TrianguloMalla{std::move(triangulo), n0, n1, n2});
    }

    cout << "Malla cargada: " << triangulos.size() << " triangulos desde " << rutaModelo << endl;
}

void Malla::construirEscena() {
    nodosBVH.clear();
    indicesBVH.resize(triangulos.size());
    iota(indicesBVH.begin(), indicesBVH.end(), 0);
    construirNodoBVH(0, indicesBVH.size());
}

int Malla::construirNodoBVH(size_t inicio, size_t fin) {
    const int indiceNodo = static_cast<int>(nodosBVH.size());
    nodosBVH.emplace_back();
    NodoBVH& nodo = nodosBVH.back();

    nodo.minimo = {numeric_limits<float>::infinity(), numeric_limits<float>::infinity(), numeric_limits<float>::infinity()};
    nodo.maximo = {-numeric_limits<float>::infinity(), -numeric_limits<float>::infinity(), -numeric_limits<float>::infinity()};

    array<float, 3> centroMin = nodo.minimo;
    array<float, 3> centroMax = nodo.maximo;
    for (size_t i = inicio; i < fin; ++i) {
        const Triangulo& t = triangulos[indicesBVH[i]].triangulo;
        for (int eje = 0; eje < 3; ++eje) {
            const float a = t.p1[eje], b = t.p2[eje], c = t.p3[eje];
            nodo.minimo[eje] = min(nodo.minimo[eje], min(a, min(b, c)));
            nodo.maximo[eje] = max(nodo.maximo[eje], max(a, max(b, c)));
            const float centro = (a + b + c) / 3.0f;
            centroMin[eje] = min(centroMin[eje], centro);
            centroMax[eje] = max(centroMax[eje], centro);
        }
    }

    const size_t cantidad = fin - inicio;
    if (cantidad <= 4) {
        nodo.inicio = inicio;
        nodo.cantidad = cantidad;
        return indiceNodo;
    }

    int ejeMayor = 0;
    for (int eje = 1; eje < 3; ++eje) {
        if (centroMax[eje] - centroMin[eje] > centroMax[ejeMayor] - centroMin[ejeMayor])
            ejeMayor = eje;
    }
    const size_t medio = inicio + cantidad / 2;
    nth_element(indicesBVH.begin() + static_cast<ptrdiff_t>(inicio),
                indicesBVH.begin() + static_cast<ptrdiff_t>(medio),
                indicesBVH.begin() + static_cast<ptrdiff_t>(fin),
                [&](size_t ia, size_t ib) {
                    const Triangulo& a = triangulos[ia].triangulo;
                    const Triangulo& b = triangulos[ib].triangulo;
                    const float ca = (a.p1[ejeMayor] + a.p2[ejeMayor] + a.p3[ejeMayor]) / 3.0f;
                    const float cb = (b.p1[ejeMayor] + b.p2[ejeMayor] + b.p3[ejeMayor]) / 3.0f;
                    return ca < cb;
                });

    // No conservar referencias a elementos de nodosBVH entre llamadas recursivas:
    // emplace_back puede realocar el vector.
    const int izquierdo = construirNodoBVH(inicio, medio);
    const int derecho = construirNodoBVH(medio, fin);
    nodosBVH[indiceNodo].izquierdo = izquierdo;
    nodosBVH[indiceNodo].derecho = derecho;
    return indiceNodo;
}

bool Malla::cajaInterseca(const NodoBVH& nodo, const Ray& ray, float distanciaMaxima) const {
    float tMin = 0.0f;
    float tMax = distanciaMaxima;
    for (int eje = 0; eje < 3; ++eje) {
        const float origen = ray.origen[eje];
        const float direccion = ray.direccion[eje];
        if (fabs(direccion) < 1e-8f) {
            if (origen < nodo.minimo[eje] || origen > nodo.maximo[eje]) return false;
            continue;
        }
        float t1 = (nodo.minimo[eje] - origen) / direccion;
        float t2 = (nodo.maximo[eje] - origen) / direccion;
        if (t1 > t2) swap(t1, t2);
        tMin = max(tMin, t1);
        tMax = min(tMax, t2);
        if (tMax < tMin) return false;
    }
    return true;
}

PD Malla::interpolarNormal(const TrianguloMalla& t, const PD& punto) const {
    const PD& p0 = t.triangulo.p1;
    const PD& p1 = t.triangulo.p2;
    const PD& p2 = t.triangulo.p3;
    const PD e0 = p1 - p0;
    const PD e1 = p2 - p0;
    const PD v = punto - p0;

    const float d00 = e0.dot(e0);
    const float d01 = e0.dot(e1);
    const float d11 = e1.dot(e1);
    const float d20 = v.dot(e0);
    const float d21 = v.dot(e1);
    const float denominador = d00 * d11 - d01 * d01;
    if (fabs(denominador) < 1e-12f) return t.triangulo.normal;

    const float b1 = (d11 * d20 - d01 * d21) / denominador;
    const float b2 = (d00 * d21 - d01 * d20) / denominador;
    const float b0 = 1.0f - b1 - b2;
    return normalizada(b0 * t.n1 + b1 * t.n2 + b2 * t.n3, t.triangulo.normal);
}

bool Malla::intersecta(const Ray& ray, PD& puntoInterseccionOut, PD& normalOut) const {
    if (triangulos.empty()) return false;

    bool hayInterseccion = false;
    float distanciaMasCercana = numeric_limits<float>::infinity();
    PD puntoMasCercano;
    PD normalMasCercana;

    auto probarTriangulo = [&](size_t indice) {
        PD punto, normal;
        if (!triangulos[indice].triangulo.intersecta(ray, punto, normal)) return;
        const float distancia = (punto - ray.origen).module();
        if (distancia < distanciaMasCercana) {
            distanciaMasCercana = distancia;
            puntoMasCercano = punto;
            normalMasCercana = triangulos[indice].triangulo.normal;
            if (suavizado) {
                // La normal suavizada solo vale si ve el rayo por el mismo lado que la cara
                // real. Si no, Ray::intersecta confunde fuera con dentro, gira la normal y
                // los rayos de sombra salen por el otro lado de la superficie.
                const PD suave = interpolarNormal(triangulos[indice], punto);
                if (suave.dot(ray.direccion) * normalMasCercana.dot(ray.direccion) > 0.0f)
                    normalMasCercana = suave;
            }
            hayInterseccion = true;
        }
    };

    if (!usarBVH || nodosBVH.empty()) {
        for (size_t i = 0; i < triangulos.size(); ++i) probarTriangulo(i);
    } else {
        vector<int> pendientes{0};
        while (!pendientes.empty()) {
            const int indiceNodo = pendientes.back();
            pendientes.pop_back();
            const NodoBVH& nodo = nodosBVH[indiceNodo];
            if (!cajaInterseca(nodo, ray, distanciaMasCercana)) continue;
            if (nodo.esHoja()) {
                for (size_t i = nodo.inicio; i < nodo.inicio + nodo.cantidad; ++i)
                    probarTriangulo(indicesBVH[i]);
            } else {
                pendientes.push_back(nodo.izquierdo);
                pendientes.push_back(nodo.derecho);
            }
        }
    }

    if (hayInterseccion) {
        puntoInterseccionOut = puntoMasCercano;
        normalOut = normalMasCercana;
    }
    return hayInterseccion;
}
