#include "ray.hpp"
#include <limits>
#include <random>
#include <cmath>
#include <iostream>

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

namespace {
void generarMuestrasAleatorias(float& u1, float& u2){
    static thread_local std::mt19937 generator(random_device{}());
    uniform_real_distribution<float> distribution(0.0f, 1.0f);

    u1 = distribution(generator);
    u2 = distribution(generator);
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
}

Ray calcularRayoAleatorio(const PD& puntoInterseccion, const PD& normal){
    return crearRayoAleatorio(puntoInterseccion, normal);
}

Ray calcularRayoAleatorioEsfera(const PD& puntoInterseccion){
	//saco TODOS los vectores aleatorios
    float u1, u2;
    generarMuestrasAleatorias(u1, u2);

    const float z = 1.0f - 2.0f * u1;
    const float radio = sqrt(1.0f - z * z);
    const float phi = 2.0f * static_cast<float>(M_PI) * u2;
    const PD direccion(radio * cos(phi), radio * sin(phi), z, 0.0f);

    return Ray(puntoInterseccion + direccion * 0.001f, direccion);
}

Emision atenuacionLuzPuntualEnMedio(const Emision& st, float d) {
    return { std::exp(-st.r * d), std::exp(-st.g * d), std::exp(-st.b * d) };
}

bool transmitanciaHastaLuz(const Escena& escena, PD origen, const PD& wi, float dist,
                           CoeficientesMedio medioActual, Emision& T)
{
    T = {1.0f, 1.0f, 1.0f};
    float restante = dist;
 
    while (restante > 0.0f) {
        Ray rayo(origen, wi);
 
        // interseccion mas cercana de ESTE tramo, solo si esta antes de la luz
        const Primitiva* golpeada = nullptr;
        float dMin = restante;
        PD pHit, nHit, pAux, nAux;
 
        for (const auto& prim : escena.primitivas) {
            if (prim->intersecta(rayo, pAux, nAux)) {
                float d = (pAux - origen).module();
                if (d < dMin) { dMin = d; golpeada = prim.get(); pHit = pAux; nHit = nAux; }
            }
        }
 
        // atenuacion del tramo [origen, hit]  (o hasta la luz si no hay hit)
        T = T * atenuacionLuzPuntualEnMedio(sigmaT(medioActual), dMin);
 
        if (!golpeada)          return true;   // llegue a la luz
        if (!golpeada->esMedio) return false;  // obstaculo opaco -> sombra
 
        // cruzo la frontera de un medio: cambio en cual estoy.
        // (normal saliente: n.wi < 0 => entro; n.wi > 0 => salgo al vacio)
        bool entrando = nHit.dot(wi) < 0.0f;
        medioActual = entrando ? golpeada->coeficientesMedio   // <- tu nombre real
                               : CoeficientesMedio{};          // vacio (todo a 0)
 
        origen    = pHit + wi * 0.001f;
        restante -= dMin + 0.001f;
    }
    return true;
}

Emision calcularIntegralPonderacionLuzPuntual(PD direccionLuz, float dist, const PD& puntoInterseccionOut, const PD& normal, const Emision& factor, const Escena& escena, CoeficientesMedio coeficientesMedio, Emision emisionLuz){
	PD wi= direccionLuz / dist; //normalizo

	Ray rayoSombra(puntoInterseccionOut + normal * 0.001f, wi);
	PD puntoInterseccionRayoSombra;
	PD auxNormal;

	PD origenSombra = puntoInterseccionOut + normal * 0.001f;
    float coseno = 1.0f;

    coseno = max(0.0f, normal.dot(wi));
    if(coseno == 0.0f) return {0, 0, 0}; //no hace falta lanzar
    

	Emision T;
    if(!transmitanciaHastaLuz(escena, origenSombra, wi, dist, coeficientesMedio, T))
        return {0, 0, 0};
 
    return emisionLuz * T * factor * (coseno / (dist * dist));
}

bool Ray::intersecta(const Escena& escena, PD& puntoInterseccionOut, Emision& emisionOut, CoeficientesMedio coeficientesMedio) const{
	bool interseccionEncontrada = false;
	float distanciaMinima = numeric_limits<float>::max(); //maximo posible valor en floats
	emisionOut.r = 0;
	emisionOut.g = 0;
	emisionOut.b = 0;
	PD puntoInterseccionTemp;
	PD normal, normalAux;
	const Primitiva* primitivaCercana = nullptr;
	Emision luzIndirecta = {0,0,0};
	bool enMedio = coeficientesMedio.coeficienteAbsorcion.r > 0 || coeficientesMedio.coeficienteAbsorcion.g > 0 || coeficientesMedio.coeficienteAbsorcion.b > 0
					|| coeficientesMedio.coeficienteScattering.r > 0 || coeficientesMedio.coeficienteScattering.g > 0 || coeficientesMedio.coeficienteScattering.b > 0;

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


	if(interseccionEncontrada){
		//SI EN MEDIO Y EVENTO-------------------------------
		//calculo d
		float d;
		bool sucesoMedioSucedido = false;
		float pScattering;

		//veo si es mas grande o mas pequeño que la distancia a la interseccion
		if(enMedio){
			if(d<(puntoInterseccionOut-this->origen).module()){
				sucesoMedioSucedido = true;
				PD puntoInterseccionOut = this->origen + this->direccion * d;

				//sacar numero aleatorio para ver que evento es
				p=;

				
				if(){ //si se absorbe
					return true;
				} else { //si es scattering
					//calcular rayo aleatorio
					Ray w2 = calcularRayoAleatorioEsfera(puntoInterseccionOut);
					w2.intersecta(escena, puntoInterseccionOut, luzIndirecta, coeficientesMedio);
				}
			} else {
				enMedio = false;
				coeficientesMedio = {{0,0,0},{0,0,0}};
			}
		} else {
			enMedio = primitivaCercana->esMedio	;
			coeficientesMedio = primitivaCercana -> coeficientesMedio;
		}


		if(primitivaCercana->esEmisiva){
			emisionOut = primitivaCercana->emision;
			return true;
		}

		bool entrando = normal.dot(this->direccion) < 0.0f; //si esta mirando hacia el otro lado
		normal = entrando ? normal : normal * -1.0f;
		
		//calcular luce indirecta -----------------------------
		suceso suceso;
		float probabilidadSuceso;
		Ray w2(puntoInterseccionOut, this->direccion);//valores cualquiera temporales
		if(!sucesoMedioSucedido){
						//ruleta rusa :)
			static thread_local std::mt19937 generator(std::random_device{}());
			std::uniform_real_distribution<float> dist(0.0f, 1.0f);
			float x = dist(generator);

			float probabilidadNoMuerte = (0.9f);
			float kdPorcentaje = primitivaCercana->reflectancia.kdPorcentaje * probabilidadNoMuerte;
			float ksPorcentaje = primitivaCercana->reflectancia.ksPorcentaje * probabilidadNoMuerte;
			float ktPorcentaje = primitivaCercana->reflectancia.ktPorcentaje * probabilidadNoMuerte;

			if(x < kdPorcentaje){
				//rayo aleatorio hacia fuera (rebote)
				suceso = DIFUSO;
				probabilidadSuceso = kdPorcentaje;
				w2 = calcularRayoAleatorio(puntoInterseccionOut, normal);

			}else if(x < kdPorcentaje + ksPorcentaje){
				//reflectancia especular perfecta
				PD direccionReflectada = this->direccion - normal * 2.0f * normal.dot(this->direccion); //como mi rayo entra y no sale invierto la resta
				suceso = ESPECULAR;
				probabilidadSuceso = ksPorcentaje;
				w2 = Ray(puntoInterseccionOut + normal * 0.001f, direccionReflectada);

			}else if(x < kdPorcentaje + ksPorcentaje + ktPorcentaje){
				//refraccion perfecta con ley de Snell
				float indiceRefraccion = 1.5f; //TODO: añadir a primitiva
				float indiceRefraccionCorrecto = entrando ? (1.0f / indiceRefraccion) : indiceRefraccion; 
				float cosi = -this->direccion.dot(normal);
				float k = 1.0f - indiceRefraccionCorrecto * indiceRefraccionCorrecto * (1.0f - cosi * cosi);

				if (k < 0.0f) {
					//si no puede refractar, es un espejo
					PD direccionReflejada = this->direccion - normal * (2.0f * this->direccion.dot(normal));
					w2 = Ray(puntoInterseccionOut + normal * 0.001f, direccionReflejada);
				} else {
					PD dirRefractada = this->direccion * indiceRefraccionCorrecto + normal * (indiceRefraccionCorrecto * cosi - sqrt(k));
					//offset hacia dentro de la superficie (-normal) para atravesarla
					w2 = Ray(puntoInterseccionOut - normal * 0.001f, dirRefractada);
				}
				suceso = TRANSMISION;
				probabilidadSuceso = ktPorcentaje;
			}else{
				suceso = MUERTE;
			}
		}

		if(suceso != MUERTE && !sucesoMedioSucedido){
			PD puntoInterseccionAux;
			if(w2.intersecta(escena, puntoInterseccionAux, luzIndirecta, enMedio)){
				//float coseno = max(0.0f, normal.dot(w2.direccion));
				
				luzIndirecta = (luzIndirecta * BRDF(primitivaCercana->reflectancia, suceso)) / probabilidadSuceso;
			}
		}
		
		
		//calculo rayos de sombra ----------------------------------
		Emision emLuz = {0,0,0};

		if(suceso==DIFUSO){
			for(auto& luzPuntual : escena.lucesPuntuales){
				PD direccionLuz = luzPuntual->posicion - puntoInterseccionOut;
				float dist = direccionLuz.module();
				//TODO: hacer que si es scattering el factor sea otro
				emLuz = emLuz + calcularIntegralPonderacionLuzPuntual(direccionLuz, dist, puntoInterseccionOut, normal, primitivaCercana->reflectancia.kd / M_PI, escena, coeficientesMedio, emLuz);
			}
		}

		//luz directa en medio
		if(sucesoMedioSucedido){

		}

		emisionOut = emLuz + luzIndirecta;
		emisionOut = emisionOut * coeficientesMedio.coeficienteScattering / pScattering; //TODO; no se si /pScattering va aqui
	}
	return interseccionEncontrada;
}
