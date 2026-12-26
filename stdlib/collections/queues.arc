import "../list.arc"

class Stack
  var items = []
  fn push(self, value) then append_list(self.items, value) end
  fn pop(self) then return remove(self.items, len_of(self.items) - 1) end
  fn peek(self) then return self.items[len_of(self.items) - 1] end
end

# Two stacks give amortized constant time for FIFO operations.
class Queue
  var incoming = []
  var outgoing = []
  fn enqueue(self, value) then append_list(self.incoming, value) end
  fn dequeue(self) then
    if len_of(self.outgoing) == 0 then
      self.outgoing = reverse_list(self.incoming)
      self.incoming = []
    end
    return remove(self.outgoing, len_of(self.outgoing) - 1)
  end
end

class Deque
  var items = []
  fn push_front(self, value) then insert(self.items, 0, value) end
  fn push_back(self, value) then append_list(self.items, value) end
  fn pop_front(self) then return remove(self.items, 0) end
  fn pop_back(self) then return remove(self.items, len_of(self.items) - 1) end
end

class PriorityQueue
  var heap = []

  fn push(self, priority, value) then
    var i = len_of(self.heap)
    append_list(self.heap, null)
    while i > 0 then
      var parent = to_int((i - 1) / 2)
      if self.heap[parent][0] <= priority then break end
      self.heap[i] = self.heap[parent]
      i = parent
    end
    self.heap[i] = [priority, value]
  end

  fn pop(self) then
    var first = self.heap[0]
    var n = len_of(self.heap) - 1
    var last = remove(self.heap, n)
    var i = 0
    while i * 2 + 1 < n then
      var child = i * 2 + 1
      if child + 1 < n then
        if self.heap[child + 1][0] < self.heap[child][0] then child = child + 1 end
      end
      if last[0] <= self.heap[child][0] then break end
      self.heap[i] = self.heap[child]
      i = child
    end
    if n > 0 then self.heap[i] = last end
    return first[1]
  end
end
