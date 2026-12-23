#ifndef PRIMITIVA_HPP
#define PRIMITIVA_HPP

#include "../geometria/pd.hpp"
#include "../image.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>

class Ray; // Declaración adelantada porque sino hay dependencia circular.

struct Reflectancia {
    Emision kd{0.0f, 0.0f, 0.0f};
    float kdPorcentaje{0.0f};
    Emision ks{0.0f, 0.0f, 0.0f};
    float ksPorcentaje{0.0f};
    Emision kt{0.0f, 0.0f, 0.0f};
    float ktPorcentaje{0.0f};

    Reflectancia(
        Emision kdIn = {0.0f, 0.0f, 0.0f},
        Emision ksIn = {0.0f, 0.0f, 0.0f},
        Emision ktIn = {0.0f, 0.0f, 0.0f}
    ) : kd(kdIn), ks(ksIn), kt(ktIn) {
        float maxKd = std::max({kd.r, kd.g, kd.b});
        float maxKs = std::max({ks.r, ks.g, ks.b});
        float maxKt = std::max({kt.r, kt.g, kt.b});
        float totalMax = maxKd + maxKs + maxKt;

        if(totalMax == 0.0f) {
            kdPorcentaje = 0.0f;
            ksPorcentaje = 0.0f;
            ktPorcentaje = 0.0f;
        } else {
            kdPorcentaje = maxKd / totalMax;
            ksPorcentaje = maxKs / totalMax;
            ktPorcentaje = maxKt / totalMax;
        }
    }
};

struct CoeficientesMedio {
    Emision coeficienteAbsorcion{0.0f, 0.0f, 0.0f};
    Emision coeficienteScattering{0.0f, 0.0f, 0.0f};
};

//Clase Abstracta
class Primitiva {
    public:
        Emision emision;
        Reflectancia reflectancia;
        CoeficientesMedio coeficientesMedio;
        Emision sigmaT;
        
        bool esEmisiva;
        bool esMedio;

        float indiceRefraccion;

        Emision deltaSigmaT{0.0f, 0.0f, 0.0f};
        const Primitiva* padreMedio = nullptr;

        explicit Primitiva(Emision emisionIn, Reflectancia reflectanciaIn, CoeficientesMedio coeficienteMedioIn, float indiceRefraccionIn):
        emision(emisionIn), reflectancia(reflectanciaIn), coeficientesMedio(coeficienteMedioIn), indiceRefraccion(indiceRefraccionIn)  {
            if (emision.r > 0 || emision.g > 0 || emision.b > 0) {
                esEmisiva = true;
            } else {
                esEmisiva = false;
            }
            if (coeficientesMedio.coeficienteAbsorcion.r > 0 || coeficientesMedio.coeficienteAbsorcion.g > 0 || coeficientesMedio.coeficienteAbsorcion.b > 0 ||
                coeficientesMedio.coeficienteScattering.r > 0 || coeficientesMedio.coeficienteScattering.g > 0 || coeficientesMedio.coeficienteScattering.b > 0){
                esMedio = true;
            }else{
                esMedio=false;
            }
            sigmaT=coeficientesMedio.coeficienteAbsorcion+coeficientesMedio.coeficienteScattering;
        };

        bool fronteraInvisible() const {
            return esMedio
                && std::fabs(indiceRefraccion - 1.0f) < 1e-4f
                && reflectancia.kdPorcentaje == 0.0f
                && reflectancia.ksPorcentaje == 0.0f
                && reflectancia.ktPorcentaje > 0.0f;
        }

        virtual float longitudInterior(const PD& /*o*/, const PD& /*w*/, float /*dMax*/) const { return 0.0f; }
        virtual bool contiene(const Primitiva& /*otra*/) const { return false; }
        virtual bool contienePunto(const PD& /*p*/) const { return false; }

        virtual bool intersecta(const Ray& ray, PD& puntoInterseccionOut, PD& normalOut) const = 0;

		virtual ~Primitiva() = default;
};

#endif // PRIMITIVA_HPP