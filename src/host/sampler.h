#pragma once
/* Perfilador por muestreo del host; solo se activa con DIVAEX_SAMPLE=1. */
void sampler_start(void);
void sampler_dump(const char *path);
