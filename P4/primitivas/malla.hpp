#ifndef MALLA_HPP
#define MALLA_HPP
 
#include "primitiva.hpp"
#include "triangulo.hpp"
#include "../geometria/pd.hpp"
#include "../geometria/ray.hpp"
//#include <embree4/rtcore.h>
#include <string>
#include <vector>
 
class Malla : public Primitiva {
public:
    static bool usarBVH; //para comparar tiempos
 
    Malla(const std::string& rutaObj, float escala, PD posicion, bool suavizado, Emision emisionIn, Reflectancia reflectanciaIn, CoeficientesMedio coeficientesMedioIn, float indiceRefraccionIn);
    ~Malla() override;
    Malla(const Malla&) = delete; //el device y la escena de embree no se pueden copiar
    Malla& operator=(const Malla&) = delete;
 
    bool intersecta(const Ray& ray, PD& puntoInterseccionOut, PD& normalOut) const override;
 
private:
    struct TrianguloMalla {
        Triangulo triangulo;
        PD n1, n2, n3; //normales de los vertices
    };
 
    std::vector<TrianguloMalla> triangulos;
    // RTCDevice device = nullptr;
    // RTCScene escenaEmbree = nullptr;
    bool suavizado;
 
    void cargarObj(const std::string& rutaObj, float escala, PD posicion);
    void construirEscena(); //embree hace la BVH automáticamente aqui
    PD interpolarNormal(const TrianguloMalla& t, const PD& punto) const;
};
 
#endif // MALLA_HPP
 