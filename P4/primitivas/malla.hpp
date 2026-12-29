#ifndef MALLA_HPP
#define MALLA_HPP

#include "primitiva.hpp"

#include <embree4/rtcore.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

class Ray;

class Malla : public Primitiva {
public:
    Malla(const std::string& rutaModelo, PD escala, PD posicion, PD rotacion,
          bool suavizado, Emision emisionIn, Reflectancia reflectanciaIn,
          CoeficientesMedio coeficientesMedioIn, float indiceRefraccionIn);
    ~Malla() override;

    Malla(const Malla&) = delete;
    Malla& operator=(const Malla&) = delete;

    bool intersecta(const Ray& ray, PD& puntoInterseccionOut, PD& normalOut) const override;
    bool estaCargada() const { return escenaEmbree != nullptr && !caras.empty(); }

private:
    std::vector<std::array<float, 3>> vertices;
    std::vector<std::array<std::uint32_t, 3>> caras;
    std::vector<std::array<float, 3>> normales;
    // Embree usa estos vectores hasta que se libera la escena.
    RTCDevice dispositivoEmbree = nullptr;
    RTCScene escenaEmbree = nullptr;
    bool suavizado;

    void cargarModelo(const std::string& rutaModelo, PD escala, PD posicion, PD rotacion);
    bool construirEscena();
};

#endif // MALLA_HPP
