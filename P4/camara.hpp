#ifndef CAMARA_HPP
#define CAMARA_HPP

#include "geometria/pd.hpp"
#include "image.hpp"
#include "escena.hpp"
#include <vector>

class Camara {
	public:
		Camara(PD origenIn, PD leftIn, PD upIn, PD forwardIn, int widthIn, int heightIn, const Escena& escenaIn, int raysPerPixelIn, float exposicionIn = 0.0f);
		PD origen; 
		PD left; 
		PD up; 
		PD forward;

		int width, height;
		float anchoDePixel;
		float altoDePixel;

		PD puntoPrimerPixel;
		PD uLeft;
		PD uUp;

		const Escena& escena;
		int raysPerPixel;
		float exposicion;

		Emision generateRay(int i, int j, float multiplierX, float multiplierY);
		Emision generateKRays(int i, int j, int k);
		void imprimirImagen(const char *path);

};

#endif // CAMARA_HPP