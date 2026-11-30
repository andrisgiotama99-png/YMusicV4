#ifndef EDJ_VERB_H
#define EDJ_VERB_H

/* Edjing Mix v7.42.00 Dattorro plate tank, reconstructed from libsoundsystem.so.
 * Same public shape as the old port so the audio pipeline only swaps the backend. */

struct sEdjVerb;
typedef struct sEdjVerb EdjVerb;

struct sEdjVerb *EdjVerb_create(int rate);
void EdjVerb_delete(struct sEdjVerb *v);
void EdjVerb_reset(struct sEdjVerb *v);
void EdjVerb_setRate(struct sEdjVerb *v, int rate);

void EdjVerb_setPreDelaySamples(struct sEdjVerb *v, int samples);
void EdjVerb_setPreFilterCoeff(struct sEdjVerb *v, double coeff);
void EdjVerb_setInputHpfCoeff(struct sEdjVerb *v, double coeff);
void EdjVerb_setInputDiffusion(struct sEdjVerb *v, double g1, double g2);
void EdjVerb_setDecay(struct sEdjVerb *v, double decay);
void EdjVerb_setDamping(struct sEdjVerb *v, double damping);

void EdjVerb_process(struct sEdjVerb *v, double in);
double EdjVerb_getLeft(struct sEdjVerb *v);
double EdjVerb_getRight(struct sEdjVerb *v);

/* Coefficients exactly as crevdat_set_color / cfolpf_set_cutOff / cfohpf_set_cutOff. */
double EdjVerb_onePoleLowPassCoeff(double cutoffHz, int rate);
double EdjVerb_highPassCoeff(double cutoffHz, int rate);

#endif
