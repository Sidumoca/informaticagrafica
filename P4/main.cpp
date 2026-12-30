// En P4  "cmake -S . -B build", "cmake --build ./build/" y "./build/main ./escenas/<archivo.json>"
// Cada escena guarda una salida PNG con curva gamma en outputs/.

#include <vector>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <cmath>
#include <stdexcept>
#include "primitivas/triangulo.hpp"
#include "primitivas/esfera.hpp"
#include "primitivas/monolito.hpp"
#include "primitivas/plano.hpp"
#include "primitivas/malla.hpp"
#include "primitivas/primitiva.hpp"
#include "geometria/ray.hpp"
#include "geometria/pd.hpp"
#include "camara.hpp"
#include "escena.hpp"
#include "luzPuntual.hpp"

#include "nlohmann/json.hpp"

using nlohmann::json;
namespace fs = std::filesystem;

Emision leerColor(const json& object, const char* nombre) {
    if (!object.contains(nombre)) {
        return {0.0f, 0.0f, 0.0f};
    }

    const json& color = object.at(nombre);
    return {
        color.value("r", 0.0f),
        color.value("g", 0.0f),
        color.value("b", 0.0f)
    };
}

Emision leerEmision(const json& object) {
    return leerColor(object, "emision");
}

Reflectancia leerReflectancia(const json& object) {
    return Reflectancia{
        leerColor(object, "kd"),
        leerColor(object, "ks"),
        leerColor(object, "kt")
    };
}

CoeficientesMedio leerCoeficientesMedio(const json& object){
	return CoeficientesMedio{
		object.contains("coeficienteAbsorcion")
			? leerColor(object, "coeficienteAbsorcion")
			: (object.contains("sigma_a") ? leerColor(object, "sigma_a") : Emision{0.0f, 0.0f, 0.0f}),
		object.contains("coeficienteScattering")
			? leerColor(object, "coeficienteScattering")
			: (object.contains("sigma_s") ? leerColor(object, "sigma_s") : Emision{0.0f, 0.0f, 0.0f})
	};
}

float leerIndiceRefraccion(const json& object) {
	if(!object.contains("indiceRefraccion")) {
		return 1.5f;
	}
	return object.value("indiceRefraccion", 1.0f);
}

int main(int argc, char* argv[]) {

	if (argc < 2) {
		std::cerr << "Uso: " << argv[0] << " <archivo.json>\n";
		return 1;
	}

	std::ifstream f(argv[1]);
	json data = json::parse(f);
	
	Escena escena;
	
	const json& cameraConfig = data["camera"];
	const json& renderConfig = data["render"];
	const PD origenCamara(
		cameraConfig["position"][0].get<float>(),
		cameraConfig["position"][1].get<float>(),
		cameraConfig["position"][2].get<float>(),
		1
	);
	const PD objetivo(
		cameraConfig["look_at"][0].get<float>(),
		cameraConfig["look_at"][1].get<float>(),
		cameraConfig["look_at"][2].get<float>(),
		1
	);
	PD forwardCamara = objetivo - origenCamara;
	if (forwardCamara.module() == 0.0f) {
		throw std::runtime_error("La posicion y el objetivo de la camara no pueden coincidir");
	}
	forwardCamara = forwardCamara / forwardCamara.module();

	const float fov = cameraConfig["fov"].get<float>();
	if (!(fov > 0.0f && fov < 180.0f)) {
		throw std::runtime_error("El fov de la camara debe estar entre 0 y 180 grados");
	}
	const int width = renderConfig["width"].get<int>();
	const int height = renderConfig["height"].get<int>();
	const int raysPerPixel = renderConfig["spp"].get<int>();
	const float exposicion = renderConfig.value("exposure", 0.0f);
	if (width <= 0 || height <= 0 || raysPerPixel <= 0) {
		throw std::runtime_error("width, height y spp deben ser mayores que cero");
	}

	const PD referenciaArriba(0.0f, 1.0f, 0.0f, 0.0f);
	PD derecha = forwardCamara.cross(referenciaArriba);
	if (derecha.module() == 0.0f) {
		throw std::runtime_error("La direccion de la camara no puede ser paralela al eje vertical");
	}
	derecha = derecha / derecha.module();
	const PD arriba = derecha.cross(forwardCamara);
	const float mitadAlto = std::tan(fov * static_cast<float>(M_PI) / 360.0f);
	const float mitadAncho = mitadAlto * static_cast<float>(width) / static_cast<float>(height);
	const PD leftCamara = derecha * -mitadAncho;
	const PD upCamara = arriba * mitadAlto;
	
	for(const auto& object : data["primitivas"]){
		std::string type = object["type"];

		if( type == "triangulo"){
			escena.primitivas.push_back(
				std::make_unique<Triangulo>(
					PD(
						object["p1"]["x"].get<float>(),
						object["p1"]["y"].get<float>(),
						object["p1"]["z"].get<float>(),
						1
					),
					PD(
						object["p2"]["x"].get<float>(),
						object["p2"]["y"].get<float>(),
						object["p2"]["z"].get<float>(),
						1
					),
					PD(
						object["p3"]["x"].get<float>(),
						object["p3"]["y"].get<float>(),
						object["p3"]["z"].get<float>(),
						1
					),
					leerEmision(object),
					leerReflectancia(object),
					leerCoeficientesMedio(object),
					leerIndiceRefraccion(object)
				)
			);
		} else if(type == "malla"){
			PD rotacion(0.0f, 0.0f, 0.0f, 0.0f);
			if (object.contains("rotacion")) {
				const auto& r = object["rotacion"];
				rotacion = PD(r.value("x", 0.0f), r.value("y", 0.0f), r.value("z", 0.0f), 0.0f);
			}
			auto malla = std::make_unique<Malla>(
				object["rutaObj"].get<std::string>(),
				[&object](){
					const auto& escala = object["escala"];
					if (escala.is_number()) {
						const float uniforme = escala.get<float>();
						return PD(uniforme, uniforme, uniforme, 0.0f);
					}
					return PD(
						escala["x"].get<float>(),
						escala["y"].get<float>(),
						escala["z"].get<float>(),
						0.0f
					);
				}(),
				PD(
					object["posicion"]["x"].get<float>(),
					object["posicion"]["y"].get<float>(),
					object["posicion"]["z"].get<float>(),
					1
				),
				rotacion,
				object["suavizadoTorF"].get<bool>(),
				leerEmision(object),
				leerReflectancia(object),
				leerCoeficientesMedio(object),
				leerIndiceRefraccion(object)
			);
			if (!malla->estaCargada()) {
				std::cerr << "No se ha podido cargar una malla.\n";
				return 1;
			}
			escena.primitivas.push_back(std::move(malla));
		} else if(type == "esfera"){
			escena.primitivas.push_back(
				std::make_unique<Esfera>(
					PD(
						object["centro"]["x"].get<float>(),
						object["centro"]["y"].get<float>(),
						object["centro"]["z"].get<float>(),
						1
					),
					object["radio"].get<float>(),
					leerEmision(object),
					leerReflectancia(object),
					leerCoeficientesMedio(object),
					leerIndiceRefraccion(object)
				)
			);
		} else if(type == "monolito"){
			escena.primitivas.push_back(
				std::make_unique<Monolito>(
					PD(
						object["origen"]["x"].get<float>(),
						object["origen"]["y"].get<float>(),
						object["origen"]["z"].get<float>(),
						1
					),
					PD(
						object["i"]["x"].get<float>(),
						object["i"]["y"].get<float>(),
						object["i"]["z"].get<float>(),
						0
					),
					PD(
						object["j"]["x"].get<float>(),
						object["j"]["y"].get<float>(),
						object["j"]["z"].get<float>(),
						0
					),
					PD(
						object["k"]["x"].get<float>(),
						object["k"]["y"].get<float>(),
						object["k"]["z"].get<float>(),
						0
					),
					leerEmision(object),
					leerReflectancia(object),
					leerCoeficientesMedio(object),
					leerIndiceRefraccion(object)
				)
			);
		} else if(type == "plano"){
			escena.primitivas.push_back(
				std::make_unique<Plano>(
					object["distancia"].get<float>(),
					PD(
						object["normal"]["x"].get<float>(),
						object["normal"]["y"].get<float>(),
						object["normal"]["z"].get<float>(),
						0
					),
					leerEmision(object),
					leerReflectancia(object),
					leerCoeficientesMedio(object),
					leerIndiceRefraccion(object)
				)
			);
		} else {
        	std::cerr << "Tipo de primitiva desconocido: " << type << std::endl;
    	}
	}

	for (const auto& luz : data["lucesPuntuales"]) {
		escena.lucesPuntuales.push_back(
			std::make_unique<LuzPuntual>(
				PD(
					luz["posicion"]["x"].get<float>(),
					luz["posicion"]["y"].get<float>(),
					luz["posicion"]["z"].get<float>(),
					1
				),
				Emision{
					luz["color"]["r"].get<float>(),
					luz["color"]["g"].get<float>(),
					luz["color"]["b"].get<float>()
				}
			)
		);
	}

	preprocesarMedios(escena);
	
	Camara camara(origenCamara, leftCamara, upCamara, forwardCamara, width, height, escena, raysPerPixel, exposicion);
	fs::create_directories("outputs");
	fs::path ficheroEntrada(argv[1]);
	const fs::path directorioSalida = "outputs";
	const std::string nombreBase = ficheroEntrada.stem().string();
	const fs::path rutaSalida = directorioSalida / nombreBase;
	camara.imprimirImagen(rutaSalida.c_str());
}
