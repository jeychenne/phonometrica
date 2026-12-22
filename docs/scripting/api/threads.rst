.. _threads-type:

Parallel tasks
==============

Most scripts perform one operation after another. If a slow calculation is applied to many items, :func:`parallel_map` distributes it over the cores of the processor, and is almost always sufficient. The functions of this page are intended for the less common case in which a task runs in the background while the script continues.

The keyword ``spawn`` starts the call of a function in a separate *thread*, and the script goes on without waiting for its end. Its value is a ``Thread``, from which :func:`wait` obtains the result of the function:

.. code:: phon

    function add_up(values as List)
        var total = 0
        for x in values do
            total += x
        end
        return total
    end

    var first = spawn add_up([1, 2, 3])
    var second = spawn add_up([10, 20, 30])
    print(wait(first) + wait(second))              # 66

``spawn`` must be followed by the call of a public function of the script, without options. The rules of :func:`parallel_map` apply to the values that the function receives and to the variables of the script that it uses: each thread works on its own copy, and objects that cannot be copied, such as sounds and annotations, are not available.

If you do not need the result, ``spawn`` can be used alone, as in ``spawn add_up([1, 2, 3])``. The texts that a thread displays with ``print`` appear in the same place as those of the script. An error that is not caught in a thread ends this thread only: it is raised in the script by :func:`wait`, or displayed if the script does not wait for the thread, in the same place as the texts while the script is running, and in the console after its end. A thread can continue after the end of the script; Phonometrica then waits for it before it closes.

.. function:: wait(thread as Thread)

Waits until the thread has ended, and returns the result of its function. If an error ended the thread, ``wait`` raises an error with the same message, which the script can catch as usual (see :doc:`/scripting/tutorial/errors`). The result must be a value that can be copied: a function that returns a sound, for example, causes an error.

Channels
--------

Two threads can also exchange values while they are running, through a *channel*, in which values are placed at one end and taken at the other. The following function sends its results one at a time, so that the script can use each of them as soon as it is ready:

.. code:: phon

    function find_squares(n as Integer, results as Channel)
        for i = 1 to n do
            send(results, i * i)
        end
        send(results, null)                        # no more results
    end

    var results = Channel()
    spawn find_squares(3, results)
    while var square = receive(results) do
        print(square)                              # 1, 4, 9
    end

A script that waits for a value that no thread sends would wait forever. This may occur if an error ends the thread, which is why the error is displayed in this case, even if the script holds the thread in a variable. The button **Stop** of the script editor then interrupts the script.

.. function:: Channel([capacity as Integer])

Creates a channel. By default, it can contain any number of values, and :func:`send` never waits. With a ``capacity`` greater than 0, a thread that sends a value to a full channel waits until another one takes a value from it.

------------

.. function:: send(channel as Channel, value)

Places a copy of ``value`` in the channel.

------------

.. function:: receive(channel as Channel)

Takes the oldest value from the channel and returns it. If the channel is empty, the function waits until a value is sent.

Other functions
---------------

.. function:: freeze(value)

Returns a text or an array that several threads can share. Large arrays are then sent without being copied. If the array is modified afterwards, the modification applies to a copy, as with any other value.

------------

.. function:: collect_garbage()

Releases immediately the memory of the objects that refer to each other and are no longer used. Phonometrica does this on its own, so a script rarely needs this function.
