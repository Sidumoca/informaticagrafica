#include "ray.hpp"
#include "../primitivas/esfera.hpp"
#include <limits>
#include <random>
#include <cmath>
#include <iostream>
#include <vector>
#include <algorithm>

using namespace std;

enum suceso { DIFUSO, ESPECULAR, TRANSMISION, MUERTE };

Ray::Ray(PD origenIn, PD direccionIn)
        : origen(origenIn), direccion(direccionIn)
{
    if (direccionIn.isPoint()) {
        cerr << "La direccion del rayo debe ser un vector" << endl;
    }
    else if(!origenIn.isPoint()){
        cerr << "El origen del rayo debe ser un punto" << endl;
    }else{
		float mod=direccionIn.module();
		if(mod!=0){
			if(mod!=1) direccion=direccionIn/mod; //normalizar
		}else{
			cerr << "La dirección del rayo no puede ser un vecto nulo" << endl;
		}
	}
}

Emision BRDF(Reflectancia reflectancia, suceso suceso){
	if(suceso==DIFUSO){
		return reflectancia.kd; //es precioso y se simplifica todo
	} else if(suceso==ESPECULAR){
		return reflectancia.ks; //coseno y delta se cancelan 
	} else if(suceso==TRANSMISION){
		return reflectancia.kt; //coseno y delta se cancelan
	} else{
		return {0,0,0};
	}
}

void generarMuestrasAleatorias(float& u1, float& u2){
    static thread_local std::mt19937 generator(random_device{}());
    uniform_real_distribution<float> distribution(0.0f, 1.0f);

    u1 = distribution(generator);
    u2 = distribution(generator);
}

inline float uniforme01(){
    static thread_local std::mt19937 generator(random_device{}());
    static thread_local uniform_real_distribution<float> distribution(0.0f, 1.0f);
    return distribution(generator);
}

Ray crearRayoAleatorio(const PD& puntoInterseccion, const PD& normal){
    float u1, u2;
    generarMuestrasAleatorias(u1, u2);

    const float cosTheta = sqrt(1.0f - u1);
    const float sinTheta = sqrt(u1);

    const float phi =
        2.0f * static_cast<float>(M_PI) * u2;

    PD n = normal / normal.module();

    PD referencia;
    if (abs(n[0]) < 0.9f) {
        referencia = PD(1.0f, 0.0f, 0.0f, 0.0f);
    } else {
        referencia = PD(0.0f, 1.0f, 0.0f, 0.0f);
    }

    PD t = referencia.cross(n);
    t = t / t.module();

    PD b = n.cross(t);
    b = b / b.module();

    PD direccion =
          t * (sinTheta * cos(phi))
        + b * (sinTheta * sin(phi))
        + n * cosTheta;

    const float ladoOffset = direccion.dot(n) >= 0.0f ? 1.0f : -1.0f;
    return Ray(puntoInterseccion + n * (ladoOffset * 0.001f), direccion);
}


Ray calcularRayoAleatorio(const PD& puntoInterseccion, const PD& normal){
    return crearRayoAleatorio(puntoInterseccion, normal);
}

Ray calcularRayoAleatorioEsfera(const PD& puntoInterseccion){
    float u1, u2;
    generarMuestrasAleatorias(u1, u2);

    const float z = 1.0f - 2.0f * u1;
    const float radio = sqrt(max(0.0f, 1.0f - z * z));
    const float phi = 2.0f * static_cast<float>(M_PI) * u2;
    const PD direccion(radio * cos(phi), radio * sin(phi), z, 0.0f);

    return Ray(puntoInterseccion, direccion);
}

void preprocesarMedios(Escena& escena){
	vector<Primitiva*> medios;
	escena.mediosSoloEsferas = true;
	for(auto& p : escena.primitivas){
		if(!p->esMedio) continue;
		if(dynamic_cast<const Esfera*>(p.get()) == nullptr){
			escena.mediosSoloEsferas = false;
		}
		medios.push_back(p.get());
	}
	cout << "Medios solo esferas: " << (escena.mediosSoloEsferas ? "true" : "false") << endl;

	for(Primitiva* i : medios){
		const Primitiva* padre = nullptr;
		for(const Primitiva* j : medios){
			if(j == i || !j->contiene(*i)) continue;
			if(padre == nullptr || padre->contiene(*j)) padre = j;
		}
		i->padreMedio = padre;
		const Emision sp = padre ? padre->sigmaT : Emision{0.0f, 0.0f, 0.0f};
		i->deltaSigmaT = { i->sigmaT.r - sp.r, i->sigmaT.g - sp.g, i->sigmaT.b - sp.b };
	}

	escena.oclusoresSombra.clear();
	escena.mediosSombra.clear();
	for(auto& p : escena.primitivas){
		if(!p->fronteraInvisible()) escena.oclusoresSombra.push_back(p.get());
		if(p->esMedio){
			const Emision& d = p->deltaSigmaT;
			if(d.r != 0.0f || d.g != 0.0f || d.b != 0.0f) escena.mediosSombra.push_back(p.get()); //por si es igual que el padre, no cambia la atenuacion
		}
	}
}

bool transmitanciaHastaLuz(const Escena& escena, const PD& origen, const PD& wi, float dist, const Emision& sigmaT, Emision& T){
    //si hay algo opaco en el medio
    const Ray rayo(origen, wi);
    const float dist2 = dist * dist;
    PD punto, normal;
    for(const Primitiva* prim : escena.oclusoresSombra){
        if(prim->intersecta(rayo, punto, normal)){
            const PD v = punto - origen;
            if(v.dot(v) < dist2) return false;
        }
    }

    if(!escena.mediosSoloEsferas){ //formula mas simple del enunciado
        float d = dist; 
		for(const auto& prim : escena.primitivas){
			if(prim->fronteraInvisible() && prim->intersecta(rayo, punto, normal))
				d = min(d, (punto - origen).module()); //cuento solo la distancia al primer choque
		}
		T = { exp(-sigmaT.r * d), exp(-sigmaT.g * d), exp(-sigmaT.b * d) };
        return true;
    }

    //Cada medio calcula él solo su entrada y su salida, así que no hace falta buscar puntos de intersección ni ir tramo a tramo
	//la zona entre medios daria 1, asi que no se tiene que calcular
    float tr = 0.0f, tg = 0.0f, tb = 0.0f;
    for(const Primitiva* medio : escena.mediosSombra){
        const float L = medio->longitudInterior(origen, wi, dist);
        tr += medio->deltaSigmaT.r * L;
        tg += medio->deltaSigmaT.g * L;
        tb += medio->deltaSigmaT.b * L;
    }
    T = { exp(-max(tr, 0.0f)), exp(-max(tg, 0.0f)), exp(-max(tb, 0.0f)) };
    return true;
}

Emision luzDirectaPuntual(const PD& posLuz, const Emision& emisionLuz, const PD& punto,
                          const Escena& escena, const Emision& factor, const Emision& sigmaT, const PD* normal = nullptr){
    const PD dirLuz = posLuz - punto;
    const float dist = dirLuz.module();
    if(dist < 1e-6f) return {0.0f, 0.0f, 0.0f};
    const PD wi = dirLuz / dist;

    PD origenSombra = punto;
    float coseno = 1.0f;
    if(normal != nullptr){
        coseno = std::max(0.0f, normal->dot(wi));
        if(coseno == 0.0f) return {0.0f, 0.0f, 0.0f};
        origenSombra = punto + (*normal) * 0.001f;
    }

	Emision T;
    if(!transmitanciaHastaLuz(escena, origenSombra, wi, dist, sigmaT, T)){
        return {0.0f, 0.0f, 0.0f};
    }
	return emisionLuz * T * factor * (coseno / (dist * dist));
}

bool Ray::intersecta(const Escena& escena, PD& puntoInterseccionOut, Emision& emisionOut, CoeficientesMedio coeficientesMedio) const{
	emisionOut.r = 0;
	emisionOut.g = 0;
	emisionOut.b = 0;

	bool interseccionEncontrada = false;
	float distanciaMinima = numeric_limits<float>::max();
	PD puntoInterseccionTemp;
	PD normal, normalAux;
	const Primitiva* primitivaCercana = nullptr;

	//calculo la interseccion ---------------------------
	for(const auto& primitiva : escena.primitivas) {
		if(primitiva->intersecta(*this, puntoInterseccionTemp, normalAux)) {
			float distancia = (puntoInterseccionTemp - origen).module();
			if(distancia < distanciaMinima) {
				distanciaMinima = distancia;
				primitivaCercana = primitiva.get();
				puntoInterseccionOut = puntoInterseccionTemp;
				normal = normalAux;
				interseccionEncontrada = true;
			}
		}
	}

	if(!interseccionEncontrada) return false;

	//MEDIOSS _----------------------------------------------
	const Emision sigmaT = coeficientesMedio.coeficienteAbsorcion + coeficientesMedio.coeficienteScattering;
	const float sigmaMax = max({sigmaT.r, sigmaT.g, sigmaT.b});
	Emision pesoSuperficie = {1.0f, 1.0f, 1.0f};
	if(sigmaMax > 0.0f){ //si en medio
		const float d = -log(1.0f - uniforme01()) / sigmaMax;
		if(d < distanciaMinima){ //si evento
			const PD puntoMedio = this->origen + this->direccion * d;
			puntoInterseccionOut = puntoMedio;

			const Emision& sigmaS = coeficientesMedio.coeficienteScattering;
			float albedo = 0.0f; //"Single Scattering Albedo" asi por la teoria
			if(sigmaT.r > 0.0f) albedo = max(albedo, sigmaS.r / sigmaT.r);
			if(sigmaT.g > 0.0f) albedo = max(albedo, sigmaS.g / sigmaT.g);
			if(sigmaT.b > 0.0f) albedo = max(albedo, sigmaS.b / sigmaT.b);
			albedo = min(albedo, 0.95f); //como poco hay un 5% de probabilidad de absorcion 

			if(!(uniforme01() < albedo)) return true; //si es absorcion

			const float inv = 1.0f / (sigmaMax * albedo);
			//σs e^(−σt·d) / (p(d) α) desarollado, sustituyendo p(d)
			const Emision pesoEvento = {
				sigmaS.r * exp((sigmaMax - sigmaT.r) * d) * inv,
				sigmaS.g * exp((sigmaMax - sigmaT.g) * d) * inv,
				sigmaS.b * exp((sigmaMax - sigmaT.b) * d) * inv
			};

			const float faseEscalar = 1.0f / (4.0f * static_cast<float>(M_PI));
			const Emision fase = {faseEscalar, faseEscalar, faseEscalar};
			Emision emLuz = {0.0f, 0.0f, 0.0f};
			for(const auto& luzPuntual : escena.lucesPuntuales){
				emLuz = emLuz + luzDirectaPuntual(luzPuntual->posicion, luzPuntual->emision,
				                                  puntoMedio, escena, fase, sigmaT);
			}

			Emision luzIndirecta = {0.0f, 0.0f, 0.0f};
			Ray w2 = calcularRayoAleatorioEsfera(puntoMedio);
			PD puntoInterseccionAux;
			w2.intersecta(escena, puntoInterseccionAux, luzIndirecta, coeficientesMedio);

			emisionOut = (emLuz + luzIndirecta) * pesoEvento;
			return true;
		}

		//e^(−σt·z) / e^(−σm·z) un poquillo desarollado
		pesoSuperficie = {
			exp((sigmaMax - sigmaT.r) * distanciaMinima),
			exp((sigmaMax - sigmaT.g) * distanciaMinima),
			exp((sigmaMax - sigmaT.b) * distanciaMinima)
		};
	}

	if(primitivaCercana->esEmisiva){
		emisionOut = primitivaCercana->emision * pesoSuperficie;
		return true;
	}

	bool entrando = normal.dot(this->direccion) < 0.0f; //si esta mirando hacia el otro lado
	normal = entrando ? normal : normal * -1.0f;

	//calcular luz indirecta -----------------------------
	suceso tipoSuceso = MUERTE;
	float probabilidadSuceso = 1.0f;
	bool cruzaFrontera = false;
	Ray w2(puntoInterseccionOut, this->direccion); //valores cualquiera temporales
	
	//ruleta rusa :)
	const float x = uniforme01();

	float probabilidadNoMuerte = 0.9f;
	float kdPorcentaje = primitivaCercana->reflectancia.kdPorcentaje * probabilidadNoMuerte;
	float ksPorcentaje = primitivaCercana->reflectancia.ksPorcentaje * probabilidadNoMuerte;
	float ktPorcentaje = primitivaCercana->reflectancia.ktPorcentaje * probabilidadNoMuerte;

	if(x < kdPorcentaje){
		//rayo aleatorio hacia fuera (rebote)
		tipoSuceso = DIFUSO;
		probabilidadSuceso = kdPorcentaje;
		w2 = calcularRayoAleatorio(puntoInterseccionOut, normal);

	}else if(x < kdPorcentaje + ksPorcentaje){
		//reflectancia especular perfecta
		PD direccionReflectada = this->direccion - normal * 2.0f * normal.dot(this->direccion); //como mi rayo entra y no sale invierto la resta
		tipoSuceso = ESPECULAR;
		probabilidadSuceso = ksPorcentaje;
		w2 = Ray(puntoInterseccionOut + normal * 0.001f, direccionReflectada);

	}else if(x < kdPorcentaje + ksPorcentaje + ktPorcentaje){
		//refraccion perfecta con ley de Snell
		float indiceRefraccion = primitivaCercana->indiceRefraccion;
		float indiceRefraccionCorrecto = entrando ? (1.0f / indiceRefraccion) : indiceRefraccion;
		float cosi = -this->direccion.dot(normal);
		float k = 1.0f - indiceRefraccionCorrecto * indiceRefraccionCorrecto * (1.0f - cosi * cosi);

		if(k < 0.0f){
			//si no puede refractar, es un espejo
			PD direccionReflejada = this->direccion - normal * (2.0f * this->direccion.dot(normal));
			w2 = Ray(puntoInterseccionOut + normal * 0.001f, direccionReflejada);
		}else{
			PD dirRefractada = this->direccion * indiceRefraccionCorrecto
				+ normal * (indiceRefraccionCorrecto * cosi - sqrt(k));
			//offset hacia dentro de la superficie (-normal) para atravesarla
			w2 = Ray(puntoInterseccionOut - normal * 0.001f, dirRefractada);
			cruzaFrontera = true;
		}
		tipoSuceso = TRANSMISION;
		probabilidadSuceso = ktPorcentaje;
	}

	CoeficientesMedio medioSiguiente = coeficientesMedio;
	if(cruzaFrontera){
		if(entrando) medioSiguiente = primitivaCercana->coeficientesMedio;
		else medioSiguiente = primitivaCercana->padreMedio
			? primitivaCercana->padreMedio->coeficientesMedio : CoeficientesMedio{};
	}

	Emision luzIndirecta = {0,0,0};
	if(tipoSuceso != MUERTE){
		PD puntoInterseccionAux;
		if(w2.intersecta(escena, puntoInterseccionAux, luzIndirecta, medioSiguiente)){
			luzIndirecta = (luzIndirecta * BRDF(primitivaCercana->reflectancia, tipoSuceso)) / probabilidadSuceso;
		}
	}

	//calculo rayos de sombra ----------------------------------
	Emision emLuz = {0,0,0};
	const Emision& kd = primitivaCercana->reflectancia.kd;
	if(kd.r > 0.0f || kd.g > 0.0f || kd.b > 0.0f){
		const Emision factor = kd / static_cast<float>(M_PI);
		for(const auto& luzPuntual : escena.lucesPuntuales){
			emLuz = emLuz + luzDirectaPuntual(luzPuntual->posicion, luzPuntual->emision,
			                                  puntoInterseccionOut, escena, factor, sigmaT, &normal);
		}
	}

	emisionOut = (emLuz + luzIndirecta) * pesoSuperficie;
	return true;
}
