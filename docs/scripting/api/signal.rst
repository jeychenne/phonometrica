Events
======

A *signal* informs the functions that are connected to it that something happened, for example that a file was added to the project. Signals are mainly used in :ref:`plugins <plugin-events>`, where the signals of Phonometrica are listed. They are not available in scripts
that are run :ref:`from a terminal <command-line>`.

The following example defines a signal that several scripts of a plugin could use:

.. code:: phon

    const SPEAKER_CHANGED = create_signal()

    function display_speaker(code)
        print("Current speaker: {code}")
    end

    connect(SPEAKER_CHANGED, display_speaker)
    emit(SPEAKER_CHANGED, "s03")       # Current speaker: s03

.. function:: create_signal()

Creates a new signal and returns its identifier.

------------

.. function:: connect(signal as String, f as Function)
              disconnect(signal as String, f as Function)

Connect a function to a signal, or disconnect it. The function receives one argument, which may be ``null``.

------------

.. function:: emit(signal as String [, value])

Executes all the functions that are connected to a signal with the argument ``value``, and returns the list of their results.
