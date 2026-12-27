#include "project/samples.h"

// Tạo bởi local/sims/make_samples.cpp: mỗi mẫu là một file project.
const std::vector<Sample>& samples()
{
    static const std::vector<Sample> all = {
        {"Find a PIN", "Try every 4-digit PIN until the hash matches", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 3,
      "input": "data",
      "output": "text",
      "to": 4
    },
    {
      "from": 5,
      "input": "number",
      "output": "round",
      "to": 6
    },
    {
      "from": 6,
      "input": "data",
      "output": "text",
      "to": 7
    },
    {
      "from": 7,
      "input": "a",
      "output": "hash",
      "to": 8
    },
    {
      "from": 11,
      "input": "b",
      "output": "port 1",
      "to": 8
    },
    {
      "from": 4,
      "input": "port 1",
      "output": "hash",
      "to": 11
    },
    {
      "from": 6,
      "input": "port 1",
      "output": "text",
      "to": 12
    },
    {
      "from": 12,
      "input": "text",
      "output": "port 1",
      "to": 9
    },
    {
      "from": 8,
      "input": "port 2",
      "output": "result",
      "to": 12
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "group": 10,
      "id": 1,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Each round tries one PIN: 0000, 0001, 0002...\nWhen its hash equals \"hash\" from outside, \"found\" is true and the group stops.",
      "numbers": {
        "height": 170,
        "width": 1300
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": 480.0
    },
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 2,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Find a 4-digit PIN from its SHA-256.\nChange the PIN in the Text node on the left and the group searches again. The group only sees the hash, not the PIN.\nDouble-click the group to look inside.",
      "numbers": {
        "height": 480,
        "width": 1330
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -140.0
    },
    {
      "choices": {},
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "text": "0427"
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 0.0
    },
    {
      "choices": {
        "Algorithm": "SHA-256"
      },
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hash",
      "x": 320.0,
      "y": 0.0
    },
    {
      "choices": {},
      "group": 10,
      "id": 5,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Round Number",
      "x": 0.0,
      "y": 0.0
    },
    {
      "choices": {
        "Base": "Decimal"
      },
      "group": 10,
      "id": 6,
      "inputLabels": {},
      "inputs": {
        "digits": "4",
        "number": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Number to Text",
      "x": 320.0,
      "y": 0.0
    },
    {
      "choices": {
        "Algorithm": "SHA-256"
      },
      "group": 10,
      "id": 7,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hash",
      "x": 640.0,
      "y": 0.0
    },
    {
      "choices": {
        "Compare as": "Bytes",
        "Condition": "a = b"
      },
      "group": 10,
      "id": 8,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Compare",
      "x": 960.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 9,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 1000.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 10,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Find the PIN",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Group",
      "x": 640.0,
      "y": 0.0
    },
    {
      "choices": {},
      "group": 10,
      "id": 11,
      "inputLabels": {
        "port 1": "hash"
      },
      "inputs": {
        "port 1": {
          "hex": ""
        },
        "port 10": {
          "hex": ""
        },
        "port 11": {
          "hex": ""
        },
        "port 12": {
          "hex": ""
        },
        "port 13": {
          "hex": ""
        },
        "port 14": {
          "hex": ""
        },
        "port 15": {
          "hex": ""
        },
        "port 16": {
          "hex": ""
        },
        "port 2": {
          "hex": ""
        },
        "port 3": {
          "hex": ""
        },
        "port 4": {
          "hex": ""
        },
        "port 5": {
          "hex": ""
        },
        "port 6": {
          "hex": ""
        },
        "port 7": {
          "hex": ""
        },
        "port 8": {
          "hex": ""
        },
        "port 9": {
          "hex": ""
        }
      },
      "labels": {
        "port 1": "hash"
      },
      "numbers": {},
      "stored": "00",
      "toggles": {},
      "type": "Group Inputs",
      "x": 640.0,
      "y": 260.0
    },
    {
      "choices": {
        "Repeat": "N times"
      },
      "group": 10,
      "id": 12,
      "inputLabels": {
        "port 1": "pin",
        "port 2": "found"
      },
      "inputs": {
        "port 1": {
          "hex": ""
        },
        "port 10": {
          "hex": ""
        },
        "port 11": {
          "hex": ""
        },
        "port 12": {
          "hex": ""
        },
        "port 13": {
          "hex": ""
        },
        "port 14": {
          "hex": ""
        },
        "port 15": {
          "hex": ""
        },
        "port 16": {
          "hex": ""
        },
        "port 2": {
          "hex": ""
        },
        "port 3": {
          "hex": ""
        },
        "port 4": {
          "hex": ""
        },
        "port 5": {
          "hex": ""
        },
        "port 6": {
          "hex": ""
        },
        "port 7": {
          "hex": ""
        },
        "port 8": {
          "hex": ""
        },
        "port 9": {
          "hex": ""
        }
      },
      "labels": {
        "port 1": "pin",
        "port 2": "found"
      },
      "numbers": {
        "block size": 16,
        "rounds": 10000,
        "stop when": 1
      },
      "stored": "0001",
      "toggles": {
        "Join all blocks": true,
        "Join all lines": true,
        "Join all rounds": false,
        "Keep a table of rounds": false,
        "Skip failed rounds": false
      },
      "type": "Group Outputs",
      "x": 1280.0,
      "y": 0.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"Try a password list", "Hash each word of a list until one matches", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 6,
      "input": "data",
      "output": "text",
      "to": 7
    },
    {
      "from": 7,
      "input": "a",
      "output": "hash",
      "to": 8
    },
    {
      "from": 4,
      "input": "data",
      "output": "text",
      "to": 5
    },
    {
      "from": 11,
      "input": "text",
      "output": "port 1",
      "to": 6
    },
    {
      "from": 3,
      "input": "port 1",
      "output": "text",
      "to": 11
    },
    {
      "from": 11,
      "input": "b",
      "output": "port 2",
      "to": 8
    },
    {
      "from": 5,
      "input": "port 2",
      "output": "hash",
      "to": 11
    },
    {
      "from": 6,
      "input": "port 1",
      "output": "text",
      "to": 12
    },
    {
      "from": 12,
      "input": "text",
      "output": "port 1",
      "to": 9
    },
    {
      "from": 8,
      "input": "port 2",
      "output": "result",
      "to": 12
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "group": 10,
      "id": 1,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Each round gets one line of \"passwords\".\nWhen its hash equals \"hash\", \"found\" is true and the group stops.",
      "numbers": {
        "height": 170,
        "width": 1300
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": 330.0
    },
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 2,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Find a password with a word list.\nThe list is in the upper Text node, one word per line. Change the password in the lower one; the group only sees its hash.\nDouble-click the group to look inside.",
      "numbers": {
        "height": 680,
        "width": 1330
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -140.0
    },
    {
      "choices": {},
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "text": "123456\npassword\nqwerty\nletmein\ndragon\nmonkey\nxorbench\nsunshine"
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "text": "xorbench"
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 260.0
    },
    {
      "choices": {
        "Algorithm": "SHA-256"
      },
      "id": 5,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hash",
      "x": 320.0,
      "y": 260.0
    },
    {
      "choices": {},
      "group": 10,
      "id": 6,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 320.0,
      "y": 0.0
    },
    {
      "choices": {
        "Algorithm": "SHA-256"
      },
      "group": 10,
      "id": 7,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hash",
      "x": 640.0,
      "y": 0.0
    },
    {
      "choices": {
        "Compare as": "Bytes",
        "Condition": "a = b"
      },
      "group": 10,
      "id": 8,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Compare",
      "x": 960.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 9,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 1000.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 10,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Try each password",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Group",
      "x": 660.0,
      "y": 0.0
    },
    {
      "choices": {},
      "group": 10,
      "id": 11,
      "inputLabels": {
        "port 1": "passwords",
        "port 2": "hash"
      },
      "inputs": {
        "port 1": {
          "hex": ""
        },
        "port 10": {
          "hex": ""
        },
        "port 11": {
          "hex": ""
        },
        "port 12": {
          "hex": ""
        },
        "port 13": {
          "hex": ""
        },
        "port 14": {
          "hex": ""
        },
        "port 15": {
          "hex": ""
        },
        "port 16": {
          "hex": ""
        },
        "port 2": {
          "hex": ""
        },
        "port 3": {
          "hex": ""
        },
        "port 4": {
          "hex": ""
        },
        "port 5": {
          "hex": ""
        },
        "port 6": {
          "hex": ""
        },
        "port 7": {
          "hex": ""
        },
        "port 8": {
          "hex": ""
        },
        "port 9": {
          "hex": ""
        }
      },
      "labels": {
        "port 1": "passwords",
        "port 2": "hash"
      },
      "numbers": {},
      "stored": "0001",
      "toggles": {},
      "type": "Group Inputs",
      "x": 0.0,
      "y": 0.0
    },
    {
      "choices": {
        "Repeat": "Each line"
      },
      "group": 10,
      "id": 12,
      "inputLabels": {
        "port 1": "password",
        "port 2": "found"
      },
      "inputs": {
        "port 1": {
          "hex": ""
        },
        "port 10": {
          "hex": ""
        },
        "port 11": {
          "hex": ""
        },
        "port 12": {
          "hex": ""
        },
        "port 13": {
          "hex": ""
        },
        "port 14": {
          "hex": ""
        },
        "port 15": {
          "hex": ""
        },
        "port 16": {
          "hex": ""
        },
        "port 2": {
          "hex": ""
        },
        "port 3": {
          "hex": ""
        },
        "port 4": {
          "hex": ""
        },
        "port 5": {
          "hex": ""
        },
        "port 6": {
          "hex": ""
        },
        "port 7": {
          "hex": ""
        },
        "port 8": {
          "hex": ""
        },
        "port 9": {
          "hex": ""
        }
      },
      "labels": {
        "port 1": "password",
        "port 2": "found"
      },
      "numbers": {
        "block size": 16,
        "rounds": 10,
        "stop when": 1
      },
      "stored": "0001",
      "toggles": {
        "Join all blocks": true,
        "Join all lines": false,
        "Join all rounds": false,
        "Keep a table of rounds": false,
        "Skip failed rounds": false
      },
      "type": "Group Outputs",
      "x": 1280.0,
      "y": 0.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"See patterns in ECB", "The same message with AES-ECB and AES-CBC", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 1,
      "input": "plaintext",
      "output": "text",
      "to": 4
    },
    {
      "from": 1,
      "input": "plaintext",
      "output": "text",
      "to": 5
    },
    {
      "from": 2,
      "input": "key",
      "output": "data",
      "to": 4
    },
    {
      "from": 2,
      "input": "key",
      "output": "data",
      "to": 5
    },
    {
      "from": 3,
      "input": "iv",
      "output": "data",
      "to": 5
    },
    {
      "from": 4,
      "input": "data",
      "output": "ciphertext",
      "to": 6
    },
    {
      "from": 5,
      "input": "data",
      "output": "ciphertext",
      "to": 7
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 8,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Why ECB is not safe.\nThe same message is encrypted twice. ECB turns equal blocks into equal blocks, so the pattern stays; CBC hides it.\nSelect \"ECB ciphertext\", click Inspect in its panel and open Blocks: equal blocks have the same color.",
      "numbers": {
        "height": 686,
        "width": 860
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -70.0
    },
    {
      "choices": {},
      "id": 1,
      "inputLabels": {},
      "inputs": {
        "text": "ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! "
      },
      "labels": {},
      "name": "Repeated message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 60.0
    },
    {
      "choices": {},
      "id": 2,
      "inputLabels": {},
      "inputs": {
        "data": "00112233445566778899aabbccddeeff"
      },
      "labels": {},
      "name": "Key",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 234.0
    },
    {
      "choices": {},
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "data": "a0a1a2a3a4a5a6a7a8a9aaabacadaeaf"
      },
      "labels": {},
      "name": "IV",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 423.0
    },
    {
      "choices": {
        "Mode": "ECB"
      },
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "iv": "",
        "key": "",
        "plaintext": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {
        "PKCS#7 padding": true
      },
      "type": "AES Encrypt",
      "x": 290.0,
      "y": 92.0
    },
    {
      "choices": {
        "Mode": "CBC"
      },
      "id": 5,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "iv": "",
        "key": "",
        "plaintext": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {
        "PKCS#7 padding": true
      },
      "type": "AES Encrypt",
      "x": 290.0,
      "y": 302.0
    },
    {
      "choices": {
        "Block size": "16 bytes"
      },
      "id": 6,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "name": "ECB ciphertext",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Analyze",
      "x": 580.0,
      "y": 62.0
    },
    {
      "choices": {
        "Block size": "16 bytes"
      },
      "id": 7,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "name": "CBC ciphertext",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Analyze",
      "x": 580.0,
      "y": 306.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"Crack repeating XOR", "Recover the key and message from the ciphertext", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 1,
      "input": "a",
      "output": "text",
      "to": 3
    },
    {
      "from": 2,
      "input": "b",
      "output": "text",
      "to": 3
    },
    {
      "from": 3,
      "input": "data",
      "output": "result",
      "to": 4
    },
    {
      "from": 4,
      "input": "text",
      "output": "result",
      "to": 5
    },
    {
      "from": 4,
      "input": "text",
      "output": "key",
      "to": 6
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 7,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Break a repeating XOR key.\nThe message is hidden with a short key that repeats. XOR Crack finds the key from the ciphertext alone, by looking for text that reads like English.\nTry another key, repeated to be as long as the message, or a shorter message, and see when it stops working.",
      "numbers": {
        "height": 481,
        "width": 1150
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -70.0
    },
    {
      "choices": {},
      "id": 1,
      "inputLabels": {},
      "inputs": {
        "text": "The old lighthouse stood at the end of the narrow road. Every evening the keeper climbed the stairs, lit the lamp and wrote a few lines in a thick notebook. He noted the wind, the ships that passed and the birds that rested on the rail. When the storm came in October the light never went out, and in the morning three small boats were safe in the harbour."
      },
      "labels": {},
      "name": "Secret message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 60.0
    },
    {
      "choices": {},
      "id": 2,
      "inputLabels": {},
      "inputs": {
        "text": "tigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertiger"
      },
      "labels": {},
      "name": "Key, repeated",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 234.0
    },
    {
      "choices": {
        "Type": "Text"
      },
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {
        "Allow different lengths": true
      },
      "type": "XOR",
      "x": 290.0,
      "y": 150.0
    },
    {
      "choices": {
        "Key": "Repeating",
        "Use candidate": "1"
      },
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "data": "",
        "max key length": "32"
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "XOR Crack",
      "x": 580.0,
      "y": 150.0
    },
    {
      "choices": {},
      "id": 5,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "name": "Recovered message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 870.0,
      "y": 60.0
    },
    {
      "choices": {},
      "id": 6,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "name": "Recovered key",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 870.0,
      "y": 234.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"Avalanche effect", "One changed bit changes half of the hash", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 1,
      "input": "data",
      "output": "text",
      "to": 3
    },
    {
      "from": 1,
      "input": "data",
      "output": "text",
      "to": 2
    },
    {
      "from": 2,
      "input": "data",
      "output": "result",
      "to": 4
    },
    {
      "from": 3,
      "input": "a",
      "output": "hash",
      "to": 5
    },
    {
      "from": 4,
      "input": "b",
      "output": "hash",
      "to": 5
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 6,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "One bit changes everything.\nFlip Bits changes a single bit of the message, and about half of the bits of the hash change.\nPick another byte or bit in Flip Bits, or another algorithm in both Hash nodes. The last node shows how many bits differ.",
      "numbers": {
        "height": 528,
        "width": 1150
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -70.0
    },
    {
      "choices": {},
      "id": 1,
      "inputLabels": {},
      "inputs": {
        "text": "Change one bit and look at the hash."
      },
      "labels": {},
      "name": "Message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 177.0
    },
    {
      "choices": {
        "Flip": "One bit"
      },
      "id": 2,
      "inputLabels": {},
      "inputs": {
        "bit": "0",
        "byte": "0",
        "data": ""
      },
      "labels": {},
      "name": "One bit changed",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Flip Bits",
      "x": 290.0,
      "y": 60.0
    },
    {
      "choices": {
        "Algorithm": "SHA-256"
      },
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "name": "Hash of the message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hash",
      "x": 290.0,
      "y": 294.0
    },
    {
      "choices": {
        "Algorithm": "SHA-256"
      },
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "name": "Hash after the change",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hash",
      "x": 580.0,
      "y": 124.0
    },
    {
      "choices": {
        "Compare as": "Bytes",
        "Condition": "a = b"
      },
      "id": 5,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "name": "How many bits differ",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Compare",
      "x": 870.0,
      "y": 166.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"Reuse a nonce", "Two AES-CTR messages with one nonce give each other away", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 1,
      "input": "plaintext",
      "output": "text",
      "to": 5
    },
    {
      "from": 3,
      "input": "key",
      "output": "data",
      "to": 5
    },
    {
      "from": 4,
      "input": "iv",
      "output": "data",
      "to": 5
    },
    {
      "from": 2,
      "input": "plaintext",
      "output": "text",
      "to": 6
    },
    {
      "from": 3,
      "input": "key",
      "output": "data",
      "to": 6
    },
    {
      "from": 4,
      "input": "iv",
      "output": "data",
      "to": 6
    },
    {
      "from": 5,
      "input": "a",
      "output": "ciphertext",
      "to": 7
    },
    {
      "from": 6,
      "input": "b",
      "output": "ciphertext",
      "to": 7
    },
    {
      "from": 7,
      "input": "a",
      "output": "result",
      "to": 8
    },
    {
      "from": 1,
      "input": "b",
      "output": "text",
      "to": 8
    },
    {
      "from": 8,
      "input": "text",
      "output": "result",
      "to": 9
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 10,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Never use a nonce twice.\nTwo messages are encrypted with AES-CTR, the same key and the same nonce. XOR of the two ciphertexts removes the key, so knowing one message gives away the other.\nPut a different nonce on one of the AES nodes and the last text turns into noise.",
      "numbers": {
        "height": 860,
        "width": 1440
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -130.0
    },
    {
      "choices": {},
      "id": 1,
      "inputLabels": {},
      "inputs": {
        "text": "Meet me at the old bridge at noon."
      },
      "labels": {},
      "name": "Message the attacker knows",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 379.0
    },
    {
      "choices": {},
      "id": 2,
      "inputLabels": {},
      "inputs": {
        "text": "The password is open sesame, John."
      },
      "labels": {},
      "name": "Secret message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 553.0
    },
    {
      "choices": {},
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "data": "10171e252c333a41484f565d646b7279"
      },
      "labels": {},
      "name": "Key",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "data": "a0a1a2a3a4a5a6a7a8a9aaabacadaeaf"
      },
      "labels": {},
      "name": "Nonce, used twice",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 190.0
    },
    {
      "choices": {
        "Mode": "CTR"
      },
      "id": 5,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "iv": "",
        "key": "",
        "plaintext": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {
        "PKCS#7 padding": true
      },
      "type": "AES Encrypt",
      "x": 290.0,
      "y": 142.0
    },
    {
      "choices": {
        "Mode": "CTR"
      },
      "id": 6,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "iv": "",
        "key": "",
        "plaintext": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {
        "PKCS#7 padding": true
      },
      "type": "AES Encrypt",
      "x": 290.0,
      "y": 332.0
    },
    {
      "choices": {
        "Type": "Bytes"
      },
      "id": 7,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "name": "XOR of both ciphertexts",
      "numbers": {},
      "stored": "",
      "toggles": {
        "Allow different lengths": false
      },
      "type": "XOR",
      "x": 580.0,
      "y": 262.0
    },
    {
      "choices": {
        "Type": "Bytes"
      },
      "id": 8,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "name": "XOR with the known message",
      "numbers": {},
      "stored": "",
      "toggles": {
        "Allow different lengths": false
      },
      "type": "XOR",
      "x": 870.0,
      "y": 342.0
    },
    {
      "choices": {},
      "id": 9,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "name": "What the attacker reads",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 1160.0,
      "y": 349.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"Change a CBC message", "Flip one bit of the IV to change the plaintext", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 1,
      "input": "plaintext",
      "output": "text",
      "to": 4
    },
    {
      "from": 2,
      "input": "key",
      "output": "data",
      "to": 4
    },
    {
      "from": 3,
      "input": "iv",
      "output": "data",
      "to": 4
    },
    {
      "from": 3,
      "input": "data",
      "output": "data",
      "to": 5
    },
    {
      "from": 4,
      "input": "ciphertext",
      "output": "ciphertext",
      "to": 6
    },
    {
      "from": 2,
      "input": "key",
      "output": "data",
      "to": 6
    },
    {
      "from": 5,
      "input": "iv",
      "output": "result",
      "to": 6
    },
    {
      "from": 6,
      "input": "text",
      "output": "plaintext",
      "to": 7
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 8,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "CBC does not protect against changes.\nSomeone flips one bit of the IV on the way. Decryption still works, and 100 coins become 900, without knowing the key.\nSwitch both AES nodes to GCM and connect the tag: the change is found and decryption fails.",
      "numbers": {
        "height": 686,
        "width": 1150
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -130.0
    },
    {
      "choices": {},
      "id": 1,
      "inputLabels": {},
      "inputs": {
        "text": "Pay 100 coins to Bob."
      },
      "labels": {},
      "name": "Order",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 2,
      "inputLabels": {},
      "inputs": {
        "data": "212c37424d58636e79848f9aa5b0bbc6"
      },
      "labels": {},
      "name": "Key",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 363.0
    },
    {
      "choices": {},
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "data": "50555a5f64696e73787d82878c91969b"
      },
      "labels": {},
      "name": "IV",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 174.0
    },
    {
      "choices": {
        "Mode": "CBC"
      },
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "iv": "",
        "key": "",
        "plaintext": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {
        "PKCS#7 padding": true
      },
      "type": "AES Encrypt",
      "x": 290.0,
      "y": 86.0
    },
    {
      "choices": {
        "Flip": "One bit"
      },
      "id": 5,
      "inputLabels": {},
      "inputs": {
        "bit": "3",
        "byte": "4",
        "data": ""
      },
      "labels": {},
      "name": "IV changed on the way",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Flip Bits",
      "x": 290.0,
      "y": 276.0
    },
    {
      "choices": {
        "Mode": "CBC"
      },
      "id": 6,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "ciphertext": "",
        "iv": "",
        "key": "",
        "tag": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {
        "PKCS#7 padding": true
      },
      "type": "AES Decrypt",
      "x": 580.0,
      "y": 271.0
    },
    {
      "choices": {},
      "id": 7,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "name": "Order as received",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 870.0,
      "y": 263.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"Guess words in two messages", "Crib dragging on two texts with one nonce", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 1,
      "input": "plaintext",
      "output": "text",
      "to": 5
    },
    {
      "from": 3,
      "input": "key",
      "output": "data",
      "to": 5
    },
    {
      "from": 4,
      "input": "nonce",
      "output": "data",
      "to": 5
    },
    {
      "from": 2,
      "input": "plaintext",
      "output": "text",
      "to": 6
    },
    {
      "from": 3,
      "input": "key",
      "output": "data",
      "to": 6
    },
    {
      "from": 4,
      "input": "nonce",
      "output": "data",
      "to": 6
    },
    {
      "from": 5,
      "input": "a",
      "output": "ciphertext",
      "to": 7
    },
    {
      "from": 6,
      "input": "b",
      "output": "ciphertext",
      "to": 7
    },
    {
      "from": 7,
      "input": "xored",
      "output": "result",
      "to": 8
    },
    {
      "from": 8,
      "input": "text",
      "output": "other text",
      "to": 9
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 10,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Read two secrets by guessing words.\nBoth messages use the same nonce, so XOR of the ciphertexts is XOR of the messages. Crib Drag tries the guess at every position and lists the places where the other message becomes readable.\nMake the guess longer with what you read, such as north gate, and more of both messages appears.",
      "numbers": {
        "height": 860,
        "width": 1440
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -130.0
    },
    {
      "choices": {},
      "id": 1,
      "inputLabels": {},
      "inputs": {
        "text": "Bring the documents to the north gate before midnight."
      },
      "labels": {},
      "name": "First secret message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 2,
      "inputLabels": {},
      "inputs": {
        "text": "Nobody knows that the password is still swordfish2024."
      },
      "labels": {},
      "name": "Second secret message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 553.0
    },
    {
      "choices": {},
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "data": "31363b40454a4f54595e63686d72777c81868b90959a9fa4a9aeb3b8bdc2c7cc"
      },
      "labels": {},
      "name": "Key",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 174.0
    },
    {
      "choices": {},
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "data": "707172737475767778797a7b"
      },
      "labels": {},
      "name": "Nonce, used twice",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 363.0
    },
    {
      "choices": {},
      "id": 5,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "key": "",
        "nonce": "",
        "plaintext": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "ChaCha20 Encrypt",
      "x": 290.0,
      "y": 165.0
    },
    {
      "choices": {},
      "id": 6,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "key": "",
        "nonce": "",
        "plaintext": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "ChaCha20 Encrypt",
      "x": 290.0,
      "y": 377.0
    },
    {
      "choices": {
        "Type": "Bytes"
      },
      "id": 7,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "name": "XOR of both ciphertexts",
      "numbers": {},
      "stored": "",
      "toggles": {
        "Allow different lengths": false
      },
      "type": "XOR",
      "x": 580.0,
      "y": 248.0
    },
    {
      "choices": {},
      "id": 8,
      "inputLabels": {},
      "inputs": {
        "guess": " password is ",
        "xored": ""
      },
      "labels": {},
      "name": "Try a word everywhere",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Crib Drag",
      "x": 870.0,
      "y": 251.0
    },
    {
      "choices": {},
      "id": 9,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "name": "Part of the other message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 1160.0,
      "y": 274.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
    };
    return all;
}
