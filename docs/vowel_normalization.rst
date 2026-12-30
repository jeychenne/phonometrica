.. title:: Vowel normalization: Lobanov, Nearey, Watt & Fabricius
.. meta::
   :description: Normalize the formants of vowels across speakers with the methods of Lobanov, Nearey, and Watt and Fabricius, directly in a table of measurements.

.. _vowel-normalization:

Vowel normalization
===================

The formants of a vowel depend on the length of the vocal tract: the same vowel has higher formants if the speaker has a shorter vocal tract. Vowel normalization reduces these physiological differences,
while preserving as much as possible the linguistic and the social variation. It is often necessary when several speakers are compared or displayed in the same plot.

The command is available both in :ref:`concordances <concordance-view>` and in :ref:`datasets <dataset-view>`.

1. Choose ``Transform > Normalize vowels...`` in the toolbar.
2. Choose the **method** (see below).
3. Tick the **formant columns**. Those whose name looks like a formant are already ticked.
4. Choose the column that identifies the **speaker**. Only the columns that contain text are listed: if the speakers are identified by numbers, convert the column with **Convert to text...**
   in the menu of its header first.
5. If the vowels do not have the same number of tokens, choose the **vowel column** too (see :ref:`below <vowel-weights>`).
6. Click **OK**. The normalized values are added as new columns, whose names end with the **suffix** that is displayed.

.. screenshot:: normalize
   :alt: The method, the formant columns, the speaker column and the suffix of the new columns

Exclude :ref:`outliers <outliers>` first, since they affect the means of the speaker.

.. _vowel-weights:

Frequency of the vowels
-----------------------

The Lobanov and Nearey methods rely on the mean of all the vowels of a speaker. By default, each token has the same weight, so that frequent vowels have more influence than rare ones. This is harmless
in a word list in which each vowel appears the same number of times, but in spontaneous speech, two speakers can have different means simply because they did not use the same words.

If you choose a **vowel column**, each vowel of a speaker has the same weight, whatever its number of tokens. The results are the same as without this column if the vowels are balanced. The tokens
whose vowel is empty are normalized, but they are left out of the means.

This option does not compensate for missing vowels: a speaker without any token of /u/, for instance, does not have the same reference as the others. A warning lists the speakers who
lack some of the vowels, or whose tokens of a vowel have no value for one of the formants. You can then exclude these vowels or these speakers. A vowel with very few tokens also has the same weight as
the others, although its mean is less reliable.

Choice of a method
------------------

.. list-table::
   :header-rows: 1
   :widths: 25 40 35

   * - Method
     - Principle
     - Use
   * - **Lobanov**
     - Z-scores of each formant
     - The most common method, suitable for most studies
   * - **Nearey 1**
     - Difference from the mean of each formant, on a logarithmic scale
     - Studies on a logarithmic scale
   * - **Nearey 2**
     - Difference from the mean of all formants, on a logarithmic scale
     - The same, under the assumption that a single factor, the length of the vocal tract, affects all formants
   * - **Watt & Fabricius**
     - Distance from the center of the vowel triangle
     - Vowel spaces and sound changes, if the vowels /i/ and /a/ are available

See Adank et al. (2004) and Flynn (2011) for detailed comparisons.

Definitions
-----------

In the following formulas, :math:`F_n` is the value of formant *n* for a given vowel, and the means are those of the speaker.

Lobanov
~~~~~~~

.. math::

   F_n' = \frac{F_n - \mu_n}{\sigma_n}

where :math:`\mu_n` and :math:`\sigma_n` are the mean and the standard deviation of the formant. The values have no unit and are centered around 0.

With a vowel column, :math:`\mu_n` is the mean of the vowel means, and :math:`\sigma_n` is the standard deviation of the tokens, in which each vowel has the same weight. The R package phonTools uses
the standard deviation of the vowel means instead, so that its values are on a slightly different scale.

Nearey 1 and Nearey 2
~~~~~~~~~~~~~~~~~~~~~

The first method subtracts the mean logarithm of each formant:

.. math::

   F_n' = \ln(F_n) - \overline{\ln(F_n)}

The second one subtracts the same value from all formants, namely the mean logarithm of all the formants that you ticked, which is the mean of the formant means:

.. math::

   F_n' = \ln(F_n) - \overline{\ln(F)}

Watt & Fabricius
~~~~~~~~~~~~~~~~

This method requires exactly two formants, F1 and F2, and a column that contains the vowels. Enter the labels that correspond to /i/ and /a/ in this column: each speaker must have at least
one token of each of them. The values are divided by the center *S* of a triangle:

.. math::

   F_n' = \frac{F_n}{S_n}
   \qquad
   S_n = \frac{F_n(i) + F_n(a) + F_n(u')}{3}

The first two corners of the triangle are the means of /i/ and /a/. The third one, *u'*, is a hypothetical vowel whose F1 and F2 are both equal to the mean F1 of /i/: it represents the highest and
most back vowel that the speaker could produce. The vowel /u/ itself is not used, since it is fronted in many varieties of English. The result is 1 at the center of the triangle, and 1.5 if the formant
is 50% higher than at the center.

Missing values
~~~~~~~~~~~~~~

With all the methods, a formant that was not measured is left out of the means, and its normalized value is missing too. Nearey 2 requires at least one value of each formant for each speaker.

References
----------

- Adank, Patti, Roel Smits & Roeland van Hout (2004). A comparison of vowel normalization procedures for language variation research. *Journal of the Acoustical Society of America*, 116(5), 3099–3107.
- Flynn, Nicholas (2011). Comparing vowel formant normalisation procedures. *York Papers in Linguistics*, Series 2(11), 1–28.
- Lobanov, Boris M. (1971). Classification of Russian vowels spoken by different speakers. *Journal of the Acoustical Society of America*, 49(2B), 606–608.
- Nearey, Terrance M. (1978). *Phonetic feature systems for vowels*. Indiana University Linguistics Club.
- Watt, Dominic & Anne Fabricius (2002). Evaluation of a technique for improving the mapping of multiple speakers' vowel spaces in the F1~F2 plane. *Leeds Working Papers in Linguistics and Phonetics*, 9, 159–173.
