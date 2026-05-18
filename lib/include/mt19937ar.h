#ifndef MT19937AR_H
#define MT19937AR_H

#define N 624           // used by mt-19937 PRNG
#define EWIN 100        // "encoding window" for seeding PRNG (for coefficient synchronization)

typedef struct mt19937_rng
{
    unsigned long mt[N]; // the array for the state vector
    int mti;             // initialize to mti==N+1, means mt[N] is not initialized
} MT19937;

void mt19937_seed(unsigned long s, unsigned long *mt);
unsigned long mt19937_randint(unsigned long *mt, int *mti);

#endif // MT19937AR_H