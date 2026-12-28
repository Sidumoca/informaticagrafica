#include "malla.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <fstream>
#include <iostream>
#include <limits>
#include <numeric>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace std;

bool Malla::usarBVH = true;

namespace {
struct ReferenciaCara {
    int vertice = -1;
    int normal = -1;
};

struct CaraOBJ {
    vector<ReferenciaCara> vertices;
};

int resolverIndice(int indiceOBJ, size_t cantidad) {
    if (indiceOBJ > 0) return indiceOBJ - 1;
    if (indiceOBJ < 0) return static_cast<int>(cantidad) + indiceOBJ;
    return -1;
}

ReferenciaCara leerReferencia(const string& token, size_t numVertices, size_t numNormales) {
    ReferenciaCara ref;
    string parte;
    stringstream ss(token);
    vector<string> partes;
    while (getline(ss, parte, '/')) partes.push_back(parte);

    try {
        if (!partes.empty() && !partes[0].empty())
            ref.vertice = resolverIndice(stoi(partes[0]), numVertices);
        // OBJ admite v, v/vt, v//vn y v/vt/vn.
        if (partes.size() >= 3 && !partes[2].empty())
            ref.normal = resolverIndice(stoi(partes[2]), numNormales);
    } catch (const exception&) {
        ref.vertice = -1;
        ref.normal = -1;
    }
    return ref;
}

PD normalizada(const PD& n, const PD& alternativa) {
    const float modulo = n.module();
    if (modulo > 1e-8f) return n / modulo;
    const float moduloAlternativa = alternativa.module();
    if (moduloAlternativa > 1e-8f) return alternativa / moduloAlternativa;
    return PD(0.0f, 1.0f, 0.0f, 0.0f);
}
}

Malla::Malla(const string& rutaObj, float escala, PD posicion, bool suavizado,
             Emision emisionIn, Reflectancia reflectanciaIn,
             CoeficientesMedio coeficientesMedioIn, float indiceRefraccionIn)
    : Primitiva(emisionIn, reflectanciaIn, coeficientesMedioIn, indiceRefraccionIn),
      suavizado(suavizado) {
    if (!posicion.isPoint()) {
        cerr << "La posicion de la malla debe ser un punto." << endl;
        return;
    }

    cargarObj(rutaObj, escala, posicion);
    if (!triangulos.empty()) construirEscena();
}

void Malla::cargarObj(const string& rutaObj, float escala, PD posicion) {
    ifstream fichero(rutaObj);
    if (!fichero) {
        cerr << "No se puede abrir el fichero de la malla: " << rutaObj << endl;
        return;
    }

    vector<PD> vertices;
    vector<PD> normales;
    vector<CaraOBJ> caras;
    string linea;
    size_t numeroLinea = 0;

    while (getline(fichero, linea)) {
        ++numeroLinea;
        istringstream entrada(linea);
        string tipo;
        entrada >> tipo;
        if (tipo.empty() || tipo[0] == '#') continue;

        if (tipo == "v") {
            float x, y, z;
            if (!(entrada >> x >> y >> z)) {
                cerr << "Vertice no valido en " << rutaObj << ":" << numeroLinea << endl;
                continue;
            }
            vertices.emplace_back(posicion[0] + escala * x,
                                  posicion[1] + escala * y,
                                  posicion[2] + escala * z, 1.0f);
        } else if (tipo == "vn") {
            float x, y, z;
            if (!(entrada >> x >> y >> z)) {
                cerr << "Normal no valida en " << rutaObj << ":" << numeroLinea << endl;
                continue;
            }
            normales.push_back(normalizada(PD(x, y, z, 0.0f), PD(0, 1, 0, 0)));
        } else if (tipo == "f") {
            CaraOBJ cara;
            string token;
            while (entrada >> token) {
                if (!token.empty() && token[0] == '#') break;
                cara.vertices.push_back(leerReferencia(token, vertices.size(), normales.size()));
            }
            if (cara.vertices.size() >= 3) caras.push_back(std::move(cara));
            else cerr << "Cara ignorada en " << rutaObj << ":" << numeroLinea << endl;
        }
    }

    if (vertices.empty() || caras.empty()) {
        cerr << "El OBJ no contiene vertices o caras: " << rutaObj << endl;
        return;
    }

    // Si faltan normales en el OBJ, calculamos normales de vértice promediando
    // las normales de las caras adyacentes (ponderación por área).
    vector<PD> normalesVertices(vertices.size(), PD(0, 0, 0, 0));
    for (const CaraOBJ& cara : caras) {
        for (size_t i = 1; i + 1 < cara.vertices.size(); ++i) {
            const int i0 = cara.vertices[0].vertice;
            const int i1 = cara.vertices[i].vertice;
            const int i2 = cara.vertices[i + 1].vertice;
            if (i0 < 0 || i1 < 0 || i2 < 0 ||
                static_cast<size_t>(i0) >= vertices.size() ||
                static_cast<size_t>(i1) >= vertices.size() ||
                static_cast<size_t>(i2) >= vertices.size()) continue;
            PD n = (vertices[i1] - vertices[i0]).cross(vertices[i2] - vertices[i0]);
            if (n.module() <= 1e-8f) continue;
            normalesVertices[i0] = normalesVertices[i0] + n;
            normalesVertices[i1] = normalesVertices[i1] + n;
            normalesVertices[i2] = normalesVertices[i2] + n;
        }
    }
    for (PD& n : normalesVertices) n = normalizada(n, PD(0, 1, 0, 0));

    for (const CaraOBJ& cara : caras) {
        // OBJ permite polígonos: se triangulan como un abanico.
        for (size_t i = 1; i + 1 < cara.vertices.size(); ++i) {
            const ReferenciaCara refs[3] = {cara.vertices[0], cara.vertices[i], cara.vertices[i + 1]};
            bool indicesValidos = true;
            for (const auto& ref : refs) {
                if (ref.vertice < 0 || static_cast<size_t>(ref.vertice) >= vertices.size())
                    indicesValidos = false;
            }
            if (!indicesValidos) {
                cerr << "Cara con indice de vertice invalido en " << rutaObj << endl;
                continue;
            }

            const PD& p1 = vertices[refs[0].vertice];
            const PD& p2 = vertices[refs[1].vertice];
            const PD& p3 = vertices[refs[2].vertice];
            PD normalCara = (p2 - p1).cross(p3 - p1);
            if (normalCara.module() <= 1e-8f) continue;
            normalCara = normalizada(normalCara, PD(0, 1, 0, 0));

            Triangulo triangulo(p1, p2, p3, emision, reflectancia, coeficientesMedio, indiceRefraccion);
            PD n[3];
            for (int j = 0; j < 3; ++j) {
                const int indiceNormal = refs[j].normal;
                if (indiceNormal >= 0 && static_cast<size_t>(indiceNormal) < normales.size()) {
                    n[j] = normales[indiceNormal];
                } else if (suavizado) {
                    n[j] = normalesVertices[refs[j].vertice];
                } else {
                    n[j] = normalCara;
                }
            }
            triangulos.push_back(TrianguloMalla{std::move(triangulo), n[0], n[1], n[2]});
        }
    }

    cout << "Malla cargada: " << triangulos.size() << " triangulos desde " << rutaObj << endl;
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
