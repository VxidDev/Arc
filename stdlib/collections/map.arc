import "../list.arc"

var _bucket_index = dl_sym(_arcstd_core, "arcstd_bucketIndex", 2, false)

class Map
  var buckets = [[], [], [], [], [], [], [], []]
  var size = 0

  fn lookup(self, key) then
    var bucket = self.buckets[_bucket_index(key, len_of(self.buckets))]
    for pair in bucket then
      if pair[0] == key then return pair end
    end
    return null
  end

  fn has(self, key) then
    return self.lookup(self, key) != null
  end

  fn get(self, key) then
    var pair = self.lookup(self, key)
    if pair == null then return null end
    return pair[1]
  end

  fn put(self, key, value) then
    var pair = self.lookup(self, key)
    if pair != null then
      pair[1] = value
      return false
    end
    var n = len_of(self.buckets)
    if self.size >= n then
      var expanded = []
      for i in range(0, n * 2) then append_list(expanded, []) end
      for bucket in self.buckets then
        for entry in bucket then
          append_list(expanded[_bucket_index(entry[0], n * 2)], entry)
        end
      end
      self.buckets = expanded
    end
    append_list(self.buckets[_bucket_index(key, len_of(self.buckets))], [key, value])
    self.size = self.size + 1
    return true
  end

  fn delete(self, key) then
    var bucket = self.buckets[_bucket_index(key, len_of(self.buckets))]
    var i = 0
    while i < len_of(bucket) then
      if bucket[i][0] == key then
        remove(bucket, i)
        self.size = self.size - 1
        return true
      end
      i = i + 1
    end
    return false
  end

  fn keys(self) then
    var output = []
    for bucket in self.buckets then
      for pair in bucket then append_list(output, pair[0]) end
    end
    return output
  end
end

class Set
  var entries = Map()

  fn add(self, key) then return self.entries.put(self.entries, key, true) end
  fn has(self, key) then return self.entries.has(self.entries, key) end
  fn delete(self, key) then return self.entries.delete(self.entries, key) end
  fn values(self) then return self.entries.keys(self.entries) end
end
