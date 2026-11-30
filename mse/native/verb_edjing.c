/* Edjing Mix v7.42.00 (libsoundsystem.so, arm64-v8a) Dattorro plate reverb tank.
 *
 * Reconstructed from the Ghidra decompilation of crevdat_process_and_add_mono_to_stereo,
 * crevdat_default_param, new_core_reverb_dattorro and the ccd/capf/cfolpf/cfohpf helpers.
 * Delay lengths are the binary's 29761 Hz-normalised Dattorro values, rescaled to the
 * runtime sample rate; diffusion, damping and the two input filters use the reference
 * coefficient formulas rather than paper/library defaults.
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "verb_edjing.h"

#define EDJ_REF_RATE 29761.0
#define EDJ_MAX_PREDELAY 4800
#define EDJ_TWO_PI 6.283185307179586476925286766559

/* Reference delay lengths in samples at 29761 Hz, recovered from the binary's rodata. */
#define EDJ_D_PRE        100.0
#define EDJ_D_IN1        142.0
#define EDJ_D_IN2        107.0
#define EDJ_D_IN3        379.0
#define EDJ_D_IN4        277.0
#define EDJ_D_DD1_L      672.0
#define EDJ_D_DD2_L     1800.0
#define EDJ_D_DD1_R      908.0
#define EDJ_D_DD2_R     2656.0
#define EDJ_D_PRE_L     4453.0
#define EDJ_D_PRE_R     4217.0
#define EDJ_D_POST_L    3720.0
#define EDJ_D_POST_R    3163.0

#define EDJ_GAIN_IN_A    0.75   /* array@0x001ca670 */
#define EDJ_GAIN_IN_B    0.625  /* array@0x001ca670 */
#define EDJ_GAIN_DD1    -0.7    /* array@0x001ca5e0 */
#define EDJ_GAIN_DD2     0.5    /* array@0x001ca5e0 */
#define EDJ_TANK_LPF_HZ 8000.0    /* new_core_dattorro_reverberation: 0x45fa0000 */
#define EDJ_TANK_HPF_HZ 90.0    /* new_core_dattorro_reverberation: 0x42b40000 */

typedef struct {
    double *buf;
    int size;
    int mask;
    int delay;
    int taps[4];
    int w;
} EdjDelay;

typedef struct sEdjVerb {
    int rate;
    EdjDelay pre;
    double preCoeff, preState;
    double hpfCoeff, hpfIn, hpfOut;
    EdjDelay inDiff[4];
    double inGain[4];
    EdjDelay dd1[2], preDamp[2], dd2[2], postDamp[2];
    double dampState[2];
    double damping, decay;
} EdjVerb;

static double edj_clamp(double x, double lo, double hi)
{
    return x < lo ? lo : (x > hi ? hi : x);
}

static int edj_scaled(double refSamples, int rate)
{
    int n = (int)ceil(refSamples * (double)rate / EDJ_REF_RATE);
    return n < 1 ? 1 : n;
}

static void edj_delay_init(EdjDelay *d, double refSamples, int rate)
{
    int n = edj_scaled(refSamples, rate);
    int size = 1;
    memset(d, 0, sizeof(*d));
    while (size <= n)
        size <<= 1;
    d->buf = (double *)calloc((size_t)size, sizeof(double));
    d->size = size;
    d->mask = size - 1;
    d->delay = n;
}

static void edj_delay_tap(EdjDelay *d, int tap, double refSamples, int rate)
{
    d->taps[tap] = edj_scaled(refSamples, rate) & d->mask;
}

static void edj_delay_free(EdjDelay *d)
{
    free(d->buf);
    d->buf = NULL;
}

static void edj_delay_clear(EdjDelay *d)
{
    if (d->buf)
        memset(d->buf, 0, (size_t)d->size * sizeof(double));
    d->w = 0;
}

static double edj_delay_read(const EdjDelay *d, int delay)
{
    return d->buf[(d->w - delay + d->size) & d->mask];
}

static double edj_delay_process(EdjDelay *d, double in)
{
    double out = edj_delay_read(d, d->delay);
    d->buf[d->w & d->mask] = in;
    d->w = (d->w + 1) & d->mask;
    return out;
}

static void edj_delay_write(EdjDelay *d, double in)
{
    d->buf[d->w & d->mask] = in;
    d->w = (d->w + 1) & d->mask;
}

/* capf_process: v = in - gain * delayed; out = delayed + gain * v. */
static double edj_allpass(EdjDelay *d, double gain, double in)
{
    double delayed = edj_delay_read(d, d->delay);
    double v = in - gain * delayed;
    edj_delay_write(d, v);
    return delayed + gain * v;
}

double EdjVerb_onePoleLowPassCoeff(double cutoffHz, int rate)
{
    /* cfolpf_set_cutOff: (2 - cos(w)) - sqrt((cos(w) - 2)^2 - 1) */
    double c = cos(EDJ_TWO_PI * cutoffHz / (double)rate);
    return (2.0 - c) - sqrt((c - 2.0) * (c - 2.0) - 1.0);
}

double EdjVerb_highPassCoeff(double cutoffHz, int rate)
{
    /* cfohpf_set_cutOff: exp(-2*pi*fc / rate); DAT_001b8a80 = -2*pi */
    return exp(-EDJ_TWO_PI * cutoffHz / (double)rate);
}

static void edj_build_delays(EdjVerb *v)
{
    int rate = v->rate;
    edj_delay_init(&v->pre, EDJ_D_PRE, rate);
    edj_delay_init(&v->inDiff[0], EDJ_D_IN1, rate);
    edj_delay_init(&v->inDiff[1], EDJ_D_IN2, rate);
    edj_delay_init(&v->inDiff[2], EDJ_D_IN3, rate);
    edj_delay_init(&v->inDiff[3], EDJ_D_IN4, rate);

    edj_delay_init(&v->dd1[0], EDJ_D_DD1_L, rate);
    edj_delay_init(&v->preDamp[0], EDJ_D_PRE_L, rate);
    edj_delay_tap(&v->preDamp[0], 0, 353.0, rate);
    edj_delay_tap(&v->preDamp[0], 1, 3627.0, rate);
    edj_delay_tap(&v->preDamp[0], 2, 1990.0, rate);
    edj_delay_init(&v->dd2[0], EDJ_D_DD2_L, rate);
    edj_delay_tap(&v->dd2[0], 0, 187.0, rate);
    edj_delay_tap(&v->dd2[0], 1, 1228.0, rate);
    edj_delay_init(&v->postDamp[0], EDJ_D_POST_L, rate);
    edj_delay_tap(&v->postDamp[0], 0, 1066.0, rate);
    edj_delay_tap(&v->postDamp[0], 1, 2673.0, rate);

    edj_delay_init(&v->dd1[1], EDJ_D_DD1_R, rate);
    edj_delay_init(&v->preDamp[1], EDJ_D_PRE_R, rate);
    edj_delay_tap(&v->preDamp[1], 0, 266.0, rate);
    edj_delay_tap(&v->preDamp[1], 1, 2974.0, rate);
    edj_delay_tap(&v->preDamp[1], 2, 2111.0, rate);
    edj_delay_init(&v->dd2[1], EDJ_D_DD2_R, rate);
    edj_delay_tap(&v->dd2[1], 0, 335.0, rate);
    edj_delay_tap(&v->dd2[1], 1, 1913.0, rate);
    edj_delay_init(&v->postDamp[1], EDJ_D_POST_R, rate);
    edj_delay_tap(&v->postDamp[1], 0, 121.0, rate);
    edj_delay_tap(&v->postDamp[1], 1, 1996.0, rate);

    v->inGain[0] = v->inGain[1] = EDJ_GAIN_IN_A;
    v->inGain[2] = v->inGain[3] = EDJ_GAIN_IN_B;
    v->preCoeff = EdjVerb_onePoleLowPassCoeff(EDJ_TANK_LPF_HZ, rate);
    v->hpfCoeff = EdjVerb_highPassCoeff(EDJ_TANK_HPF_HZ, rate);
}

EdjVerb *EdjVerb_create(int rate)
{
    EdjVerb *v;
    if (rate <= 0)
        rate = 48000;
    v = (EdjVerb *)calloc(1, sizeof(EdjVerb));
    if (!v)
        return NULL;
    v->rate = rate;
    edj_build_delays(v);
    v->damping = (2.0 - cos(EDJ_TWO_PI * 10600.0 / (double)rate)) -
                 sqrt((cos(EDJ_TWO_PI * 10600.0 / (double)rate) - 2.0) *
                      (cos(EDJ_TWO_PI * 10600.0 / (double)rate) - 2.0) - 1.0);
    v->decay = 0.38; /* Edjing default RVT 0.5 -> RVT*0.7 -> 0.38 */
    return v;
}

void EdjVerb_delete(EdjVerb *v)
{
    int i;
    if (!v)
        return;
    edj_delay_free(&v->pre);
    for (i = 0; i < 4; i++)
        edj_delay_free(&v->inDiff[i]);
    for (i = 0; i < 2; i++) {
        edj_delay_free(&v->dd1[i]);
        edj_delay_free(&v->preDamp[i]);
        edj_delay_free(&v->dd2[i]);
        edj_delay_free(&v->postDamp[i]);
    }
    free(v);
}

void EdjVerb_reset(EdjVerb *v)
{
    int i;
    if (!v)
        return;
    edj_delay_clear(&v->pre);
    for (i = 0; i < 4; i++)
        edj_delay_clear(&v->inDiff[i]);
    for (i = 0; i < 2; i++) {
        edj_delay_clear(&v->dd1[i]);
        edj_delay_clear(&v->preDamp[i]);
        edj_delay_clear(&v->dd2[i]);
        edj_delay_clear(&v->postDamp[i]);
        v->dampState[i] = 0.0;
    }
    v->preState = v->hpfIn = v->hpfOut = 0.0;
}

void EdjVerb_setRate(EdjVerb *v, int rate)
{
    int i, pre;
    if (!v || rate <= 0 || rate == v->rate)
        return;
    pre = v->pre.delay;
    for (i = 0; i < 4; i++)
        edj_delay_free(&v->inDiff[i]);
    edj_delay_free(&v->pre);
    for (i = 0; i < 2; i++) {
        edj_delay_free(&v->dd1[i]);
        edj_delay_free(&v->preDamp[i]);
        edj_delay_free(&v->dd2[i]);
        edj_delay_free(&v->postDamp[i]);
    }
    v->rate = rate;
    edj_build_delays(v);
    v->pre.delay = edj_clamp((double)pre, 1.0, (double)v->pre.mask + 1.0);
    EdjVerb_reset(v);
    {
        double c = cos(EDJ_TWO_PI * 10600.0 / (double)rate);
        v->damping = (2.0 - c) - sqrt((c - 2.0) * (c - 2.0) - 1.0);
    }
}

void EdjVerb_setPreDelaySamples(EdjVerb *v, int samples)
{
    if (!v || !v->pre.buf)
        return;
    v->pre.delay = edj_clamp((double)samples, 0.0, (double)v->pre.mask + 1.0);
}

void EdjVerb_setPreFilterCoeff(EdjVerb *v, double coeff)
{
    if (v)
        v->preCoeff = edj_clamp(coeff, 0.0, 1.0);
}

void EdjVerb_setInputHpfCoeff(EdjVerb *v, double coeff)
{
    if (v)
        v->hpfCoeff = edj_clamp(coeff, 0.0, 1.0);
}

void EdjVerb_setInputDiffusion(EdjVerb *v, double g1, double g2)
{
    if (!v)
        return;
    v->inGain[0] = v->inGain[1] = edj_clamp(g1, -1.0, 1.0);
    v->inGain[2] = v->inGain[3] = edj_clamp(g2, -1.0, 1.0);
}

void EdjVerb_setDecay(EdjVerb *v, double decay)
{
    if (v)
        v->decay = edj_clamp(decay, 0.0, 1.0);
}

void EdjVerb_setDamping(EdjVerb *v, double damping)
{
    if (v)
        v->damping = edj_clamp(damping, 0.0, 1.0);
}

void EdjVerb_process(EdjVerb *v, double in)
{
    double x, y, fb;
    int i;
    if (!v || !v->pre.buf)
        return;

    /* ccd_process_with_ramp -> cfolpf_process -> cfohpf_process -> four capf_process. */
    x = edj_delay_process(&v->pre, in);
    v->preState = v->preCoeff * v->preState + x * (1.0 - v->preCoeff);
    x = v->preState;
    y = (x + v->hpfCoeff * v->hpfOut) - v->hpfIn;
    v->hpfIn = x;
    v->hpfOut = y;
    x = y;
    for (i = 0; i < 4; i++)
        x = edj_allpass(&v->inDiff[i], v->inGain[i], x);

    for (i = 0; i < 2; i++) {
        /* Cross feedback reads the other half's post-damping line. */
        fb = edj_delay_read(&v->postDamp[1 - i], v->postDamp[1 - i].delay) * v->decay;
        y = x + fb;
        y = edj_allpass(&v->dd1[i], EDJ_GAIN_DD1, y);
        y = edj_delay_process(&v->preDamp[i], y);
        /* crevdat_set_length/set_color: out = damping*state + decay*(1-damping)*in. */
        v->dampState[i] = v->damping * v->dampState[i] +
                          v->decay * (1.0 - v->damping) * y;
        y = edj_allpass(&v->dd2[i], EDJ_GAIN_DD2, v->dampState[i]);
        edj_delay_write(&v->postDamp[i], y);
    }
}

double EdjVerb_getLeft(EdjVerb *v)
{
    double a;
    if (!v)
        return 0.0;
    a  = edj_delay_read(&v->preDamp[1], v->preDamp[1].taps[0]);
    a += edj_delay_read(&v->preDamp[1], v->preDamp[1].taps[1]);
    a -= edj_delay_read(&v->dd2[1], v->dd2[1].taps[1]);
    a += edj_delay_read(&v->postDamp[1], v->postDamp[1].taps[1]);
    a -= edj_delay_read(&v->preDamp[0], v->preDamp[0].taps[2]);
    a -= edj_delay_read(&v->dd2[0], v->dd2[0].taps[0]);
    a += edj_delay_read(&v->postDamp[0], v->postDamp[0].taps[0]);
    return a;
}

double EdjVerb_getRight(EdjVerb *v)
{
    double a;
    if (!v)
        return 0.0;
    a  = edj_delay_read(&v->preDamp[0], v->preDamp[0].taps[0]);
    a += edj_delay_read(&v->preDamp[0], v->preDamp[0].taps[1]);
    a -= edj_delay_read(&v->dd2[0], v->dd2[0].taps[1]);
    a += edj_delay_read(&v->postDamp[0], v->postDamp[0].taps[1]);
    a -= edj_delay_read(&v->preDamp[1], v->preDamp[1].taps[2]);
    a -= edj_delay_read(&v->dd2[1], v->dd2[1].taps[0]);
    a += edj_delay_read(&v->postDamp[1], v->postDamp[1].taps[0]);
    return a;
}
